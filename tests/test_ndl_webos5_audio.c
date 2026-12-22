// Exercise the webOS 5 audio driver with real Opus packets and a mock NDL sink.
#include <opus_multistream.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ndl_common.h"
#include "opus_fix.h"

// Keep the checks and their side effects in Release builds.
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%d: %s\n", __LINE__, #expr); abort(); } } while (0)

static const SS4S_AudioDriver *Audio = &SS4S_NDL_webOS5_AudioDriver;
static const SS4S_PlayerDriver *Player = &SS4S_NDL_webOS5_PlayerDriver;
static const unsigned char WebOSMapping[] = {0, 1, 4, 5, 2, 3};
static const unsigned char UncoupledMapping[] = {0, 1, 2, 3, 4, 5};

enum { Channels = 6, Samples = 960, SampleRate = 48000 };
static unsigned char Packet[8192];
static int PacketSize;
static OpusMSDecoder *Sink;
static int Plays;
static int Conversions;
static bool ExpectPassthrough;
static bool Audible[Channels];

pthread_mutex_t SS4S_NDL_webOS5_Lock = PTHREAD_MUTEX_INITIALIZER;
bool SS4S_NDL_webOS5_Initialized;

static void Log(SS4S_LogLevel level, const char *tag, const char *fmt, ...) {
    (void) level;
    (void) tag;
    (void) fmt;
}

SS4S_LoggingFunction *SS4S_NDL_webOS5_Log = Log;

int SS4S_NDL_webOS5_Driver_PostInit(int argc, char *argv[]) {
    (void) argc;
    (void) argv;
    return 0;
}

void SS4S_NDL_webOS5_Driver_Quit(void) {}

int NDL_DirectMediaInit(const char *appid) {
    (void) appid;
    return 0;
}

int NDL_DirectMediaLoad(NDL_DIRECTMEDIA_DATA_INFO_T *data, NDLMediaLoadCallback callback) {
    (void) data;
    (void) callback;
    CHECK(opus_multistream_decoder_ctl(Sink, OPUS_RESET_STATE) == OPUS_OK);
    return 0;
}

int NDL_DirectMediaUnload(void) {
    return 0;
}

const char *NDL_DirectMediaGetError(void) {
    return "mock NDL error";
}

int NDL_DirectAudioPlay(void *buffer, unsigned int size, long long pts) {
    (void) pts;
    Plays++;
    if (ExpectPassthrough) {
        CHECK(size == (unsigned int) PacketSize && memcmp(buffer, Packet, size) == 0);
    }
    float pcm[Samples * Channels];
    int frames = opus_multistream_decode_float(Sink, buffer, size, pcm, Samples, 0);
    CHECK(frames > 0);
    for (int i = 0; i < frames * Channels; i++) {
        if (pcm[i] > 0.02f || pcm[i] < -0.02f) {
            Audible[i % Channels] = true;
        }
    }
    return 0;
}

// Stop the feeder inside conversion so the test can reload without timing sleeps.
static pthread_barrier_t Rendezvous;
static bool PauseConversion;
static SS4S_AudioFeedResult FeedResult;

static void RendezvousWait(void) {
    int rc = pthread_barrier_wait(&Rendezvous);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

int __real_SS4S_NDLOpusFixProcess(SS4S_NDLOpusFix *fix, const unsigned char *data, size_t size);

int __wrap_SS4S_NDLOpusFixProcess(SS4S_NDLOpusFix *fix, const unsigned char *data, size_t size) {
    Conversions++;
    if (PauseConversion) {
        RendezvousWait();
        RendezvousWait();
    }
    return __real_SS4S_NDLOpusFixProcess(fix, data, size);
}

static void *FeedOnce(void *instance) {
    FeedResult = Audio->Feed(instance, Packet, PacketSize);
    return NULL;
}

static void ReloadDuringConversion(SS4S_PlayerContext *ctx, SS4S_AudioInstance *instance) {
    CHECK(pthread_barrier_init(&Rendezvous, NULL, 2) == 0);
    PauseConversion = true;
    pthread_t feeder;
    CHECK(pthread_create(&feeder, NULL, FeedOnce, instance) == 0);
    RendezvousWait();

    CHECK(pthread_mutex_trylock(&SS4S_NDL_webOS5_Lock) == 0);
    CHECK(SS4S_NDL_webOS5_ReloadMedia(ctx) == 0 && ctx->mediaLoaded);
    int afterPrime = Plays;
    pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);

    RendezvousWait();
    CHECK(pthread_join(feeder, NULL) == 0);
    PauseConversion = false;
    CHECK(pthread_barrier_destroy(&Rendezvous) == 0);
    CHECK(FeedResult == SS4S_AUDIO_FEED_NOT_READY);
    CHECK(Plays == afterPrime);
}

static void TestLayout(bool passthrough) {
    // OpusHead version 1, 5.1 at 48 kHz, channel mapping family 1.
    unsigned char header[27] = "OpusHead";
    header[8] = 1;
    header[9] = Channels;
    header[12] = SampleRate & 0xff;
    header[13] = SampleRate >> 8;
    header[18] = 1;
    header[19] = passthrough ? 4 : 6;
    header[20] = passthrough ? 2 : 0;
    memcpy(header + 21, passthrough ? WebOSMapping : UncoupledMapping, Channels);
    SS4S_AudioInfo info = {
        .codec = SS4S_AUDIO_OPUS, .sampleRate = SampleRate, .numOfChannels = Channels,
        .codecData = header, .codecDataLen = sizeof(header),
    };
    OpusMSEncoder *encoder = opus_multistream_encoder_create(SampleRate, Channels, header[19], header[20],
                                                            header + 21, OPUS_APPLICATION_AUDIO, NULL);
    CHECK(encoder != NULL);
    SS4S_PlayerContext *ctx = Player->Create(NULL);
    Player->SetWaitAudioVideoReady(ctx, true);
    SS4S_AudioInstance *instance = NULL;
    CHECK(Audio->Open(&info, &instance, ctx) == SS4S_AUDIO_OPEN_OK);
    CHECK(!ctx->mediaLoaded && (ctx->opusFix == NULL) == passthrough);

    Plays = Conversions = 0;
    float pcm[Samples * Channels];
    for (int i = 0; i < Samples; i++) {
        for (int ch = 0; ch < Channels; ch++) {
            pcm[i * Channels + ch] = i % (96 + 8 * ch) < (48 + 4 * ch) ? 0.25f : -0.25f;
        }
    }
    PacketSize = opus_multistream_encode_float(encoder, pcm, Samples, Packet, sizeof(Packet));
    CHECK(PacketSize > 0);
    CHECK(Audio->Feed(instance, Packet, PacketSize) == SS4S_AUDIO_FEED_NOT_READY);
    CHECK(Conversions == 0 && Plays == 0);

    Player->SetWaitAudioVideoReady(ctx, false);
    CHECK(SS4S_NDL_webOS5_ReloadMedia(ctx) == 0 && ctx->mediaLoaded);
    if (!passthrough) {
        ReloadDuringConversion(ctx, instance);
    }

    // Check output after the final reload, independently of any priming packets.
    memset(Audible, 0, sizeof(Audible));
    int afterPrime = Plays;
    ExpectPassthrough = passthrough;
    for (int i = 0; i < 12; i++) {
        PacketSize = opus_multistream_encode_float(encoder, pcm, Samples, Packet, sizeof(Packet));
        CHECK(PacketSize > 0);
        CHECK(Audio->Feed(instance, Packet, PacketSize) == SS4S_AUDIO_FEED_OK);
    }
    ExpectPassthrough = false;
    CHECK(Plays == afterPrime + 12);
    CHECK(Conversions == (passthrough ? 0 : 13));
    for (int ch = 0; ch < Channels; ch++) {
        CHECK(Audible[ch]);
    }
    Audio->Close(instance);
    Player->Destroy(ctx);
    opus_multistream_encoder_destroy(encoder);
}

int main(void) {
    Sink = opus_multistream_decoder_create(SampleRate, Channels, 4, 2, WebOSMapping, NULL);
    CHECK(Sink != NULL);
    TestLayout(true);
    TestLayout(false);
    opus_multistream_decoder_destroy(Sink);
    return 0;
}
