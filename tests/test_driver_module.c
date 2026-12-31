/*
 * A driver that decodes nothing: its calls succeed, and run the hooks the test has set.
 */
#include <stdlib.h>

#include "test_driver_module.h"

struct SS4S_PlayerContext {
    SS4S_Player *player;
};

SS4S_EXPORTED SS4S_TestDriverHooks SS4S_TestDriver;

static const SS4S_LibraryContext *Lib;

static void Run(SS4S_TestDriverHook *hook, const SS4S_PlayerContext *context) {
    if (hook != NULL) {
        hook(Lib, context->player);
    }
}

static SS4S_PlayerContext *CreatePlayerContext(SS4S_Player *player) {
    SS4S_PlayerContext *context = calloc(1, sizeof(SS4S_PlayerContext));
    context->player = player;
    return context;
}

static void DestroyPlayerContext(SS4S_PlayerContext *context) {
    Run(SS4S_TestDriver.destroy, context);
    free(context);
}

/* Like a driver that knows nothing about opusSurroundLayout */
static bool GetAudioCapabilities(SS4S_AudioCapabilities *capabilities, SS4S_AudioCodec wantedCodecs) {
    (void) wantedCodecs;
    capabilities->codecs = SS4S_AUDIO_PCM_S16LE;
    capabilities->maxChannels = 2;
    return true;
}

static SS4S_AudioOpenResult OpenAudio(const SS4S_AudioInfo *info, SS4S_AudioInstance **instance,
                                      SS4S_PlayerContext *context) {
    (void) info;
    Run(SS4S_TestDriver.audioOpen, context);
    *instance = (SS4S_AudioInstance *) context;
    return SS4S_AUDIO_OPEN_OK;
}

static SS4S_AudioFeedResult FeedAudio(SS4S_AudioInstance *instance, const unsigned char *data, size_t size) {
    (void) data;
    (void) size;
    Run(SS4S_TestDriver.audioFeed, (const SS4S_PlayerContext *) instance);
    return SS4S_AUDIO_FEED_OK;
}

static void CloseAudio(SS4S_AudioInstance *instance) {
    Run(SS4S_TestDriver.audioClose, (const SS4S_PlayerContext *) instance);
}

static SS4S_VideoOpenResult OpenVideo(const SS4S_VideoInfo *info, const SS4S_VideoExtraInfo *extraInfo,
                                      SS4S_VideoInstance **instance, SS4S_PlayerContext *context) {
    (void) info;
    (void) extraInfo;
    Run(SS4S_TestDriver.videoOpen, context);
    *instance = (SS4S_VideoInstance *) context;
    return SS4S_VIDEO_OPEN_OK;
}

static SS4S_VideoFeedResult FeedVideo(SS4S_VideoInstance *instance, const unsigned char *data, size_t size,
                                      SS4S_VideoFeedFlags flags) {
    (void) data;
    (void) size;
    (void) flags;
    Run(SS4S_TestDriver.videoFeed, (const SS4S_PlayerContext *) instance);
    return SS4S_VIDEO_FEED_OK;
}

static void CloseVideo(SS4S_VideoInstance *instance) {
    Run(SS4S_TestDriver.videoClose, (const SS4S_PlayerContext *) instance);
}

static SS4S_PlayerDriver PlayerDriver = {
        .Create = CreatePlayerContext,
        .Destroy = DestroyPlayerContext,
};

static const SS4S_AudioDriver AudioDriver = {
        .GetCapabilities = GetAudioCapabilities,
        .Open = OpenAudio,
        .Feed = FeedAudio,
        .Close = CloseAudio,
};

static const SS4S_VideoDriver VideoDriver = {
        .Open = OpenVideo,
        .Feed = FeedVideo,
        .Close = CloseVideo,
};

SS4S_EXPORTED bool SS4S_ModuleOpen_TEST_DRIVER(SS4S_Module *module, const SS4S_LibraryContext *context) {
    Lib = context;
    module->Name = "test-driver";
    PlayerDriver.SharedPipeline = SS4S_TestDriver.sharedPipeline;
    module->PlayerDriver = &PlayerDriver;
    module->AudioDriver = &AudioDriver;
    module->VideoDriver = &VideoDriver;
    return true;
}
