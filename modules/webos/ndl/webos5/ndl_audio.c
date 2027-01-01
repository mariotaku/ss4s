#include <stddef.h>
#include <dlfcn.h>

#include "ndl_common.h"
#include "opus_empty.h"
#include "opus_layout.h"

static int SupportsPCM6Channel = 0;

static int DriverInit(int argc, char *argv[]) {
    (void) argc;
    (void) argv;
    /*
     * webOS 7.0 introduced PCM 6-channel support as well as NDL_DirectAudioRegisterCallback.
     * We can use this to determine if the platform supports 6-channel PCM. 
     */
    SupportsPCM6Channel = dlsym(RTLD_DEFAULT, "NDL_DirectAudioRegisterCallback") != 0;
    return 0;
}

static bool GetCapabilities(SS4S_AudioCapabilities *capabilities, SS4S_AudioCodec wantedCodecs) {
    enum SS4S_AudioCodec opusCodec = SS4S_AUDIO_OPUS;
    SS4S_AudioCodec matchedCodecs = wantedCodecs & (SS4S_AUDIO_PCM_S16LE | opusCodec);
    if (matchedCodecs == 0) {
        return false;
    }
    capabilities->codecs = SS4S_AUDIO_PCM_S16LE | opusCodec;
    /*
     * Don't check for system settings to determine the number of channels, just provide 6 channels.
     * webOS should be able to down-mix that anyway.
     */
    capabilities->maxChannels = 6;
    capabilities->opusSurroundLayout = SS4S_webOS_OpusSurroundLayout;
    return true;
}

static SS4S_AudioCodec GetPreferredCodecs(const SS4S_AudioInfo *info) {
    if (info->numOfChannels == 6) {
        return SS4S_AUDIO_OPUS;
    }
    return SS4S_AUDIO_PCM_S16LE;
}

static SS4S_AudioOpenResult OpenAudio(const SS4S_AudioInfo *info, SS4S_AudioInstance **instance,
                                      SS4S_PlayerContext *context) {
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "OpenAudio called");
    pthread_mutex_lock(&SS4S_NDL_webOS5_Lock);
    SS4S_AudioOpenResult result;
    switch (info->codec) {
        case SS4S_AUDIO_PCM_S16LE: {
            const char *mode = "stereo";
            if (info->numOfChannels == 1) {
                mode = "mono";
            } else if (info->numOfChannels == 6) {
                if (SupportsPCM6Channel) {
                    mode = "6-channel";
                } else {
                    SS4S_NDL_webOS5_Log(SS4S_LogLevelWarn, "NDL", "6-channel PCM is not supported, "
                                                                  "falling back to stereo");
                }
            }
            NDL_DIRECTAUDIO_PCM_INFO_T pcmInfo = {
                    .type = NDL_AUDIO_TYPE_PCM,
                    .format = NDL_DIRECTMEDIA_AUDIO_PCM_FORMAT_S16LE,
                    .channelMode = mode,
                    .sampleRate = NDL_DIRECTMEDIA_AUDIO_PCM_SAMPLE_RATE_OF(info->sampleRate),
            };
            context->mediaInfo.audio.pcm = pcmInfo;
            break;
        }
        case SS4S_AUDIO_OPUS: {
            NDL_DIRECTMEDIA_AUDIO_OPUS_INFO_T opusInfo = {
                    .type = NDL_AUDIO_TYPE_OPUS,
                    .channels = info->numOfChannels,
                    .sampleRate = info->sampleRate / 1000.0,
            };
            /*
             * NDL gets no streamHeader: without one every set falls back to SS4S_webOS_OpusSurroundLayout, in the order
             * its decoder outputs. The header is only checked.
             */
            SS4S_OpusLayout layout;
            if (!SS4S_webOS_CheckOpusHead(info, &layout, SS4S_NDL_webOS5_Log)) {
                result = SS4S_AUDIO_OPEN_UNSUPPORTED_CODEC;
                goto finish;
            }
            if (layout.channels) {
                // Feed one empty frame to the decoder to ensure it is ready
                context->opusEmpty = SS4S_OpusEmptyCreate(layout.channels, layout.streams, layout.coupled);
                if (!context->opusEmpty) {
                    result = SS4S_AUDIO_OPEN_ERROR;
                    goto finish;
                }
            }
            context->mediaInfo.audio.opus = opusInfo;
            break;
        }
        default: {
            result = SS4S_AUDIO_OPEN_UNSUPPORTED_CODEC;
            goto finish;
        }
    }
    if (SS4S_NDL_webOS5_ReloadMedia(context) != 0) {
        SS4S_OpusEmptyDestroy(context->opusEmpty);
        context->opusEmpty = NULL;
        result = SS4S_AUDIO_OPEN_ERROR;
        goto finish;
    }
    *instance = (SS4S_AudioInstance *) context;
    result = SS4S_AUDIO_OPEN_OK;

    finish:
    pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "OpenAudio returned %d", result);
    return result;
}

static SS4S_AudioFeedResult FeedAudio(SS4S_AudioInstance *instance, const unsigned char *data, size_t size) {
    pthread_mutex_lock(&SS4S_NDL_webOS5_Lock);
    const SS4S_PlayerContext *context = (void *) instance;
    if (!context->mediaLoaded) {
        pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
        return SS4S_AUDIO_FEED_NOT_READY;
    }
    uint64_t pts = SS4S_NDL_webOS5_GetPts(context);
    int rc = NDL_DirectAudioPlay((void *) data, size, (long long) pts);
    if (rc != 0) {
        SS4S_NDL_webOS5_Log(SS4S_LogLevelWarn, "NDL", "NDL_DirectAudioPlay returned %d: %s", rc,
                            NDL_DirectMediaGetError());
        pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
        return SS4S_AUDIO_FEED_ERROR;
    }
    pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
    return SS4S_AUDIO_FEED_OK;
}

static void CloseAudio(SS4S_AudioInstance *instance) {
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "CloseAudio called");
    pthread_mutex_lock(&SS4S_NDL_webOS5_Lock);
    SS4S_PlayerContext *context = (void *) instance;
    context->mediaInfo.audio.type = 0;
    if (context->opusEmpty) {
        SS4S_OpusEmptyDestroy(context->opusEmpty);
        context->opusEmpty = NULL;
    }
    SS4S_NDL_webOS5_UnloadMedia(context);
    pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
}


const SS4S_AudioDriver SS4S_NDL_webOS5_AudioDriver = {
        .Base = {
                .Init = DriverInit,
                .PostInit = SS4S_NDL_webOS5_Driver_PostInit,
                .Quit = SS4S_NDL_webOS5_Driver_Quit,
        },
        .GetCapabilities = GetCapabilities,
        .GetPreferredCodecs = GetPreferredCodecs,
        .Open = OpenAudio,
        .Feed = FeedAudio,
        .Close = CloseAudio,
};