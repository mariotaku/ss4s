/* ndl-webos5 reports the one 5.1 Opus layout LG plays, accepts OpusHead headers that describe it, rejects the others,
 * and gives NDL no header. */

#undef NDEBUG

#include "ndl_common.h"

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The library looks this up by name, so no header declares it
bool SS4S_ModuleOpen_NDL_WEBOS5(SS4S_Module *module, const SS4S_LibraryContext *context);

static int Loads;

int NDL_DirectMediaInit(const char *appId) {
    (void) appId;
    return 0;
}

int NDL_DirectMediaQuit(void) {
    return 0;
}

const char *NDL_DirectMediaGetError(void) {
    return "";
}

int NDL_DirectMediaLoad(NDL_DIRECTMEDIA_DATA_INFO_T *data, NDLMediaLoadCallback callback) {
    (void) callback;
    assert(data->audio.type != NDL_AUDIO_TYPE_OPUS || data->audio.opus.streamHeader == NULL);
    Loads++;
    return 0;
}

int NDL_DirectMediaUnload(void) {
    return 0;
}

int NDL_DirectAudioPlay(void *buffer, unsigned int size, long long pts) {
    (void) buffer;
    (void) size;
    (void) pts;
    return 0;
}

int NDL_DirectVideoPlay(void *buffer, unsigned int size, long long pts) {
    (void) buffer;
    (void) size;
    (void) pts;
    return 0;
}

int NDL_DirectVideoGetRenderBufferLength(int *length) {
    *length = 0;
    return 0;
}

int NDL_DirectVideoSetHDRInfo(NDL_DIRECTVIDEO_HDR_INFO_T hdrInfo) {
    (void) hdrInfo;
    return 0;
}

static void Log(SS4S_LogLevel level, const char *tag, const char *fmt, ...) {
    (void) level;
    va_list args;
    va_start(args, fmt);
    printf("[%s] ", tag);
    vprintf(fmt, args);
    printf("\n");
    va_end(args);
}

typedef struct Header {
    const char *name;
    int channels;
    size_t len;
    unsigned char data[32];
} Header;

#define HEAD(version, channels, family) \
    'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', version, channels, 0, 0, 0x80, 0xBB, 0, 0, 0, 0, family

static const Header Accepted[] = {
        {"5.1", 6, 27, {HEAD(1, 6, 1), 4, 2, 0, 4, 1, 2, 3, 5}},
        {"stereo, family 1", 2, 23, {HEAD(1, 2, 1), 1, 1, 0, 1}},
        {"stereo, family 0", 2, 19, {HEAD(1, 2, 0)}},
        {"stereo, family 0, trailing byte", 2, 20, {HEAD(1, 2, 0)}},
        {"mono, family 0", 1, 19, {HEAD(1, 1, 0)}},
        {"no header", 6, 0, {0}},
};

static const Header Rejected[] = {
        {"5.1 mapping in ss4s order", 6, 27, {HEAD(1, 6, 1), 4, 2, 0, 1, 4, 5, 2, 3}},
        {"5.1 6/0", 6, 27, {HEAD(1, 6, 1), 6, 0, 0, 1, 2, 3, 4, 5}},
        {"5.1 4/2 in order", 6, 27, {HEAD(1, 6, 1), 4, 2, 0, 1, 2, 3, 4, 5}},
        {"5.1 GeForce Experience", 6, 27, {HEAD(1, 6, 1), 4, 2, 0, 1, 4, 2, 3, 5}},
        {"stereo 2/0", 2, 23, {HEAD(1, 2, 1), 2, 0, 0, 1}},
        {"stereo swapped", 2, 23, {HEAD(1, 2, 1), 1, 1, 1, 0}},
        {"family 0 with 6 channels", 6, 19, {HEAD(1, 6, 0)}},
        {"family 2", 2, 23, {HEAD(1, 2, 2), 1, 1, 0, 1}},
        {"7.1", 8, 29, {HEAD(1, 8, 1), 5, 3, 0, 6, 1, 2, 3, 4, 5, 7}},
        {"quad", 4, 25, {HEAD(1, 4, 1), 2, 2, 0, 1, 2, 3}},
        {"fewer channels than the stream", 6, 23, {HEAD(1, 2, 1), 1, 1, 0, 1}},
        {"more channels than the stream", 2, 27, {HEAD(1, 6, 1), 4, 2, 0, 4, 1, 2, 3, 5}},
        {"unknown version", 2, 19, {HEAD(0x10, 2, 0)}},
        {"wrong magic", 2, 19, {'O', 'p', 'u', 's', 'T', 'a', 'g', 's', 1, 2}},
};

/** codecData is a copy of exactly len bytes, so that Address Sanitizer sees a read past it */
static SS4S_AudioOpenResult Open(const SS4S_AudioDriver *driver, SS4S_PlayerContext *context, const Header *header,
                                 size_t len, SS4S_AudioInstance **instance) {
    unsigned char *data = NULL;
    if (len > 0) {
        data = malloc(len);
        memcpy(data, header->data, len);
    }
    SS4S_AudioInfo info = {
            .codec = SS4S_AUDIO_OPUS,
            .sampleRate = 48000,
            .numOfChannels = header->channels,
            .codecData = data,
            .codecDataLen = len,
    };
    SS4S_AudioOpenResult result = driver->Open(&info, instance, context);
    free(data);
    return result;
}

static void CheckRejected(const SS4S_AudioDriver *driver, SS4S_PlayerContext *context, const Header *header,
                          size_t len) {
    printf("Rejected: %s, %zu bytes\n", header->name, len);
    SS4S_AudioInstance *audio = NULL;
    int loads = Loads;
    assert(Open(driver, context, header, len, &audio) == SS4S_AUDIO_OPEN_UNSUPPORTED_CODEC);
    assert(audio == NULL && Loads == loads);
    assert(context->opusEmpty == NULL && context->mediaInfo.audio.type == 0);
}

int main(void) {
    SS4S_LibraryContext library = {.Log = Log};
    SS4S_Module module = {0};
    assert(SS4S_ModuleOpen_NDL_WEBOS5(&module, &library));
    const SS4S_AudioDriver *driver = module.AudioDriver;

    SS4S_AudioCapabilities capabilities = {0};
    assert(driver->GetCapabilities(&capabilities, SS4S_AUDIO_OPUS));
    const SS4S_OpusLayout *layout = &capabilities.opusSurroundLayout;
    static const uint8_t mapping[8] = {0, 1, 4, 5, 2, 3};
    assert(layout->channels == 6 && layout->streams == 4 && layout->coupled == 2);
    assert(memcmp(layout->mapping, mapping, sizeof(mapping)) == 0);

    SS4S_PlayerContext *context = module.PlayerDriver->Create(NULL);
    for (size_t i = 0; i < sizeof(Rejected) / sizeof(Rejected[0]); i++) {
        CheckRejected(driver, context, &Rejected[i], Rejected[i].len);
    }

    for (size_t i = 0; i < sizeof(Accepted) / sizeof(Accepted[0]); i++) {
        const Header *header = &Accepted[i];
        printf("Accepted: %s\n", header->name);
        SS4S_AudioInstance *audio = NULL;
        int loads = Loads;
        assert(Open(driver, context, header, header->len, &audio) == SS4S_AUDIO_OPEN_OK);
        assert(audio != NULL && Loads == loads + 1);
        driver->Close(audio);
    }

    // Every truncation of the 5.1 header, and of the family 0 one
    for (size_t len = 1; len < Accepted[0].len; len++) {
        CheckRejected(driver, context, &Accepted[0], len);
    }
    for (size_t len = 1; len < 19; len++) {
        CheckRejected(driver, context, &Accepted[2], len);
    }

    module.PlayerDriver->Destroy(context);
    return 0;
}
