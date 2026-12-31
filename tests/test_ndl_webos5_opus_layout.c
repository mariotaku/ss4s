/* ndl-webos5 reports the one 5.1 Opus layout LG plays, and rejects the others. */

#undef NDEBUG

#include "ndl_common.h"

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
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
    (void) data;
    (void) callback;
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

static SS4S_AudioOpenResult Open(const SS4S_AudioDriver *driver, SS4S_PlayerContext *context,
                                 const SS4S_OpusLayout *layout, SS4S_AudioInstance **instance) {
    unsigned char head[21 + 8] = "OpusHead";
    head[8] = 1;
    head[9] = layout->channels;
    head[18] = 1;
    head[19] = layout->streams;
    head[20] = layout->coupled;
    memcpy(head + 21, layout->mapping, layout->channels);
    SS4S_AudioInfo info = {
            .codec = SS4S_AUDIO_OPUS,
            .sampleRate = 48000,
            .numOfChannels = layout->channels,
            .codecData = head,
            .codecDataLen = 21 + layout->channels,
    };
    return driver->Open(&info, instance, context);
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

    static const SS4S_OpusLayout rejected[] = {
            {6, 6, 0, {0, 1, 2, 3, 4, 5}},
            {6, 4, 2, {0, 1, 2, 3, 4, 5}},
            {6, 4, 2, {0, 4, 1, 5, 2, 3}},
    };
    SS4S_PlayerContext *context = module.PlayerDriver->Create(NULL);
    SS4S_AudioInstance *audio = NULL;
    for (size_t i = 0; i < sizeof(rejected) / sizeof(rejected[0]); i++) {
        int loads = Loads;
        assert(Open(driver, context, &rejected[i], &audio) == SS4S_AUDIO_OPEN_UNSUPPORTED_CODEC);
        assert(audio == NULL && Loads == loads);
        assert(context->opusEmpty == NULL && context->mediaInfo.audio.type == 0);

        assert(Open(driver, context, layout, &audio) == SS4S_AUDIO_OPEN_OK);
        assert(audio != NULL && Loads == loads + 1);
        driver->Close(audio);
        audio = NULL;
    }

    module.PlayerDriver->Destroy(context);
    return 0;
}
