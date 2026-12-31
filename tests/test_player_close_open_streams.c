/*
 * SS4S_PlayerClose with streams still open has to close them, and must not hold the player mutex while the driver waits
 * for its decoder thread, which may be reporting video stats.
 */

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>

#include "ss4s.h"
#include "test_driver_module.h"

/* Counted atomically, as a feeding thread reads them while SS4S_PlayerClose runs */
static atomic_int VideoCloses, AudioCloses, Destroys;

/* A decoder thread that reports one more frame once it is told to stop, like the callback thread of NDL on webOS 4 */
static struct {
    pthread_t thread;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    bool running, stopping;
    const SS4S_LibraryContext *lib;
    uint32_t token;
} Decoder = {.mutex = PTHREAD_MUTEX_INITIALIZER, .cond = PTHREAD_COND_INITIALIZER};

static void *DecoderThread(void *player) {
    pthread_mutex_lock(&Decoder.mutex);
    while (!Decoder.stopping) {
        pthread_cond_wait(&Decoder.cond, &Decoder.mutex);
    }
    pthread_mutex_unlock(&Decoder.mutex);
    Decoder.lib->VideoStats.EndFrame(player, Decoder.token);
    return NULL;
}

static void StartDecoder(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    assert(!Decoder.running);
    Decoder.lib = lib;
    Decoder.token = lib->VideoStats.BeginFrame(player);
    assert(Decoder.token != SS4S_VIDEO_STATS_NO_TOKEN);
    Decoder.stopping = false;
    Decoder.running = true;
    int rc = pthread_create(&Decoder.thread, NULL, DecoderThread, player);
    assert(rc == 0);
}

static void JoinDecoder(void) {
    if (!Decoder.running) {
        return;
    }
    pthread_mutex_lock(&Decoder.mutex);
    Decoder.stopping = true;
    pthread_cond_broadcast(&Decoder.cond);
    pthread_mutex_unlock(&Decoder.mutex);
    pthread_join(Decoder.thread, NULL);
    Decoder.running = false;
}

static void CountVideoClose(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    (void) lib;
    (void) player;
    assert(Destroys == 0);
    VideoCloses++;
}

static void CountAudioClose(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    (void) lib;
    (void) player;
    assert(Destroys == 0);
    AudioCloses++;
}

static void CountDestroy(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    (void) lib;
    (void) player;
    Destroys++;
}

static void JoinInVideoClose(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    CountVideoClose(lib, player);
    JoinDecoder();
}

/* Like ndl-webos4, whose Destroy also closes video that is still open */
static void JoinInDestroy(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    CountDestroy(lib, player);
    JoinDecoder();
}

static SS4S_Player *OpenPlayer(void) {
    VideoCloses = AudioCloses = Destroys = 0;
    SS4S_Player *player = SS4S_PlayerOpen();
    assert(player != NULL);
    return player;
}

static void OpenStreams(SS4S_Player *player) {
    SS4S_VideoInfo videoInfo = {.codec = SS4S_VIDEO_H264, .width = 1920, .height = 1080};
    SS4S_VideoOpenResult videoResult = SS4S_PlayerVideoOpen(player, &videoInfo);
    assert(videoResult == SS4S_VIDEO_OPEN_OK);
    SS4S_AudioInfo audioInfo = {.codec = SS4S_AUDIO_PCM_S16LE, .numOfChannels = 2, .sampleRate = 48000,
                                .samplesPerFrame = 240};
    SS4S_AudioOpenResult audioResult = SS4S_PlayerAudioOpen(player, &audioInfo);
    assert(audioResult == SS4S_AUDIO_OPEN_OK);
}

static SS4S_VideoFeedResult FeedVideo(SS4S_Player *player) {
    unsigned char data[16] = {0};
    return SS4S_PlayerVideoFeed(player, data, sizeof(data), 0);
}

static SS4S_AudioFeedResult FeedAudio(SS4S_Player *player) {
    unsigned char data[16] = {0};
    return SS4S_PlayerAudioFeed(player, data, sizeof(data));
}

/* The driver waits for its decoder thread either in video Close, or only in Destroy */
static void CloseWithDecoderRunning(SS4S_TestDriverHooks *hooks, SS4S_TestDriverHook *videoClose) {
    hooks->videoClose = videoClose;
    hooks->videoFeed = StartDecoder;
    SS4S_Player *player = OpenPlayer();
    OpenStreams(player);
    SS4S_VideoFeedResult result = FeedVideo(player);
    assert(result == SS4S_VIDEO_FEED_OK);

    SS4S_PlayerClose(player);
    assert(!Decoder.running);
    assert(VideoCloses == 1 && AudioCloses == 1 && Destroys == 1);
}

static void CloseAfterStreamsClosed(SS4S_TestDriverHooks *hooks) {
    hooks->videoClose = CountVideoClose;
    hooks->videoFeed = NULL;
    SS4S_Player *player = OpenPlayer();
    OpenStreams(player);
    bool closed = SS4S_PlayerVideoClose(player);
    assert(closed);
    closed = SS4S_PlayerAudioClose(player);
    assert(closed);

    SS4S_PlayerClose(player);
    assert(VideoCloses == 1 && AudioCloses == 1 && Destroys == 1);

    /* Nothing was ever opened */
    player = OpenPlayer();
    SS4S_PlayerClose(player);
    assert(VideoCloses == 0 && AudioCloses == 0 && Destroys == 1);
}

static atomic_bool FeedEntered;
static bool FeedNested;
static bool FeedingAudio;

/* Stays inside driver Feed until SS4S_PlayerClose is waiting for it, which is when the library refuses another one */
static void FeedUntilClosing(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    (void) lib;
    if (FeedNested) {
        return;
    }
    FeedNested = true;
    FeedEntered = true;
    while (FeedingAudio ? FeedAudio(player) != SS4S_AUDIO_FEED_NOT_READY
                        : FeedVideo(player) != SS4S_VIDEO_FEED_NOT_READY) {
        assert(Destroys == 0);
        usleep(1000);
    }
    assert((FeedingAudio ? AudioCloses : VideoCloses) == 0);
    assert(Destroys == 0);
    FeedNested = false;
}

static void *FeedThread(void *player) {
    if (FeedingAudio) {
        SS4S_AudioFeedResult result = FeedAudio(player);
        assert(result == SS4S_AUDIO_FEED_OK);
    } else {
        SS4S_VideoFeedResult result = FeedVideo(player);
        assert(result == SS4S_VIDEO_FEED_OK);
    }
    /* The player may be gone by now */
    return NULL;
}

static void CloseDuringFeed(SS4S_TestDriverHooks *hooks, bool audio) {
    hooks->videoClose = CountVideoClose;
    hooks->videoFeed = audio ? NULL : FeedUntilClosing;
    hooks->audioFeed = audio ? FeedUntilClosing : NULL;
    FeedingAudio = audio;
    FeedEntered = false;
    SS4S_Player *player = OpenPlayer();
    OpenStreams(player);

    pthread_t thread;
    int rc = pthread_create(&thread, NULL, FeedThread, player);
    assert(rc == 0);
    while (!FeedEntered) {
        usleep(1000);
    }
    SS4S_PlayerClose(player);
    assert(VideoCloses == 1 && AudioCloses == 1 && Destroys == 1);
    pthread_join(thread, NULL);
}

int main(int argc, char *argv[]) {
    assert(argc > 1);
    bool shared = strcmp(argv[1], "shared") == 0;
    assert(shared || strcmp(argv[1], "independent") == 0);

    void *module = dlopen(TEST_DRIVER_MODULE, RTLD_NOW);
    assert(module != NULL);
    SS4S_TestDriverHooks *hooks = dlsym(module, "SS4S_TestDriver");
    assert(hooks != NULL);
    hooks->sharedPipeline = shared;
    hooks->audioClose = CountAudioClose;
    hooks->destroy = CountDestroy;

    SS4S_Config config = {.audioDriver = "test-driver", .videoDriver = "test-driver"};
    SS4S_Init(argc, argv, &config);
    SS4S_PostInit(argc, argv);

    hooks->destroy = JoinInDestroy;
    CloseWithDecoderRunning(hooks, JoinInVideoClose);
    CloseWithDecoderRunning(hooks, CountVideoClose);
    hooks->destroy = CountDestroy;
    CloseAfterStreamsClosed(hooks);
    CloseDuringFeed(hooks, false);
    CloseDuringFeed(hooks, true);

    SS4S_Quit();
    dlclose(module);
    return 0;
}
