#include "ndl_split_video.h"

#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL.h>

#include "StarfishMediaAPIs_C.h"

struct SS4S_NDLSplitVideo {
    StarfishMediaAPIs_C *api;
    char windowId[32];
    bool loaded;
    bool fed;
    uint64_t loadTimeUs;
    uint64_t lastFeedTimeUs;
};

static void LoadCallback(int type, int64_t numValue, const char *strValue, void *data);

static const char *VideoCodecName(NDL_VIDEO_TYPE type);

static uint64_t GetTimeUs();

bool SS4S_NDL_webOS5_SplitVideoWanted(const SS4S_PlayerContext *context) {
    const NDL_DIRECTMEDIA_DATA_INFO_T *info = &context->mediaInfo;
    if (info->video.type == 0 || VideoCodecName(info->video.type) == NULL) {
        return false;
    }
    if (info->audio.type != NDL_AUDIO_TYPE_OPUS || info->audio.opus.channels <= 2) {
        return false;
    }
    /*
     * webOS 7 added NDL_DirectAudioRegisterCallback. The downmix has only been confirmed on webOS 5, so newer
     * versions keep the combined load.
     */
    return dlsym(RTLD_DEFAULT, "NDL_DirectAudioRegisterCallback") == NULL;
}

bool SS4S_NDL_webOS5_SplitVideoLoad(SS4S_PlayerContext *context) {
    struct SS4S_NDLSplitVideo *split = context->splitVideo;
    if (split == NULL) {
        split = calloc(1, sizeof(struct SS4S_NDLSplitVideo));
        if (split == NULL) {
            return false;
        }
        split->api = StarfishMediaAPIs_create(NULL);
        if (split->api == NULL) {
            SS4S_NDL_webOS5_Log(SS4S_LogLevelError, "NDL", "Failed to create Starfish media APIs for video");
            free(split);
            return false;
        }
        context->splitVideo = split;
    }
    assert(!split->loaded);
    if (split->windowId[0] == '\0') {
        const char *windowId = SDL_webOSCreateExportedWindow(0);
        if (windowId == NULL) {
            SS4S_NDL_webOS5_Log(SS4S_LogLevelError, "NDL", "Failed to create exported window: %s", SDL_GetError());
            return false;
        }
        strncpy(split->windowId, windowId, sizeof(split->windowId) - 1);
    }
    const char *appId = getenv("APPID");
    const int width = context->mediaInfo.video.width, height = context->mediaInfo.video.height;
    char payload[1024];
    /* The load NDL builds for video, with the window that NDL would otherwise create itself */
    int payloadLen = snprintf(
        payload, sizeof(payload),
        "{\"args\":[{\"mediaTransportType\":\"DIRECTMEDIA-ES-PLAYER\",\"option\":{"
        "\"externalStreamingInfo\":{\"contents\":{\"codec\":{\"video\":\"%s\"},\"esInfo\":{\"ptsToDecode\":0,"
        "\"videoWidth\":%d,\"pauseAtDecodeTime\":true,\"videoHeight\":%d}}},"
        "\"appId\":\"%s\",\"windowId\":\"%s\","
        "\"adaptiveStreaming\":{\"maxWidth\":%d,\"maxHeight\":%d,\"maxFrameRate\":60},"
        "\"videoInfo\":{\"isGameMode\":true},\"lowDelayMode\":true}}]}",
        VideoCodecName(context->mediaInfo.video.type), width, height, appId != NULL ? appId : "",
        split->windowId, width, height);
    if (payloadLen < 0 || (size_t) payloadLen >= sizeof(payload)) {
        return false;
    }
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "Loading video in a separate player: %s", payload);
    StarfishMediaAPIs_notifyForeground(split->api);
    if (!StarfishMediaAPIs_load(split->api, payload, LoadCallback, split)) {
        SS4S_NDL_webOS5_Log(SS4S_LogLevelError, "NDL", "Failed to load video in a separate player");
        return false;
    }
    split->loaded = true;
    split->fed = false;
    split->loadTimeUs = GetTimeUs();
    split->lastFeedTimeUs = 0;

    SDL_DisplayMode mode;
    if (SDL_GetCurrentDisplayMode(0, &mode) == 0) {
        SDL_Rect src = {0, 0, width, height};
        SDL_Rect dst = {0, 0, mode.w, mode.h};
        SDL_webOSSetExportedWindow(split->windowId, &src, &dst);
    }
    if (context->hasHdrInfo) {
        SS4S_NDL_webOS5_SplitVideoSetHDRInfo(context);
    }
    return true;
}

void SS4S_NDL_webOS5_SplitVideoUnload(SS4S_PlayerContext *context) {
    struct SS4S_NDLSplitVideo *split = context->splitVideo;
    if (split == NULL || !split->loaded) {
        return;
    }
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "Unloading separate video player");
    split->loaded = false;
    if (split->fed) {
        StarfishMediaAPIs_pushEOS(split->api);
    }
    StarfishMediaAPIs_unload(split->api);
}

bool SS4S_NDL_webOS5_SplitVideoLoaded(const SS4S_PlayerContext *context) {
    return context->splitVideo != NULL && context->splitVideo->loaded;
}

SS4S_VideoFeedResult SS4S_NDL_webOS5_SplitVideoFeed(SS4S_PlayerContext *context, const unsigned char *data,
                                                    size_t size) {
    struct SS4S_NDLSplitVideo *split = context->splitVideo;
    assert(split != NULL && split->loaded);
    char payload[256], result[256] = {0};
    /* Milliseconds, like NDL feeds */
    unsigned long long pts = (GetTimeUs() - split->loadTimeUs) / 1000;
    snprintf(payload, sizeof(payload), "{\"bufferAddr\":\"%p\",\"bufferSize\":%u,\"pts\":%llu,\"esData\":1}",
             data, (unsigned int) size, pts);
    StarfishMediaAPIs_feed(split->api, payload, result, sizeof(result));
    if (strstr(result, "Ok") == NULL) {
        SS4S_NDL_webOS5_Log(SS4S_LogLevelWarn, "NDL", "Video feed failed: %s", result);
        if (strstr(result, "BufferFull") != NULL) {
            return SS4S_VIDEO_FEED_REQUEST_KEYFRAME;
        }
        return SS4S_VIDEO_FEED_ERROR;
    }
    split->fed = true;
    /* Same estimate as the NDL video path: frames waiting to render times the frame interval */
    uint64_t now = GetTimeUs();
    int queueLength = 0;
    if (split->lastFeedTimeUs > 0 && StarfishMediaAPIs_getVideoRenderQueueLength(split->api, &queueLength)) {
        float frames = queueLength > 0 ? (float) queueLength : 0.5f;
        float latency = frames * (float) (now - split->lastFeedTimeUs);
        SS4S_NDL_webOS5_Lib->VideoStats.ReportFrame(context->player, (int) latency);
    }
    split->lastFeedTimeUs = now;
    return SS4S_VIDEO_FEED_OK;
}

bool SS4S_NDL_webOS5_SplitVideoSetHDRInfo(SS4S_PlayerContext *context) {
    struct SS4S_NDLSplitVideo *split = context->splitVideo;
    if (split == NULL || !split->loaded) {
        return false;
    }
    const SS4S_VideoHDRInfo *info = &context->hdrInfo;
    char payload[1024];
    snprintf(payload, sizeof(payload),
             "{\"hdrType\":\"HDR10\",\"sei\":{"
             "\"displayPrimariesX0\":%d,\"displayPrimariesY0\":%d,"
             "\"displayPrimariesX1\":%d,\"displayPrimariesY1\":%d,"
             "\"displayPrimariesX2\":%d,\"displayPrimariesY2\":%d,"
             "\"whitePointX\":%d,\"whitePointY\":%d,"
             "\"minDisplayMasteringLuminance\":%d,\"maxDisplayMasteringLuminance\":%d,"
             "\"maxContentLightLevel\":%d,\"maxPicAverageLightLevel\":%d},"
             "\"vui\":{\"transferCharacteristics\":%d,\"colorPrimaries\":%d,\"matrixCoeffs\":%d,"
             "\"videoFullRangeFlag\":%s}}",
             info->displayPrimariesX.g, info->displayPrimariesY.g,
             info->displayPrimariesX.b, info->displayPrimariesY.b,
             info->displayPrimariesX.r, info->displayPrimariesY.r,
             info->whitePointX, info->whitePointY,
             info->minDisplayMasteringLuminance, info->maxDisplayMasteringLuminance,
             info->maxContentLightLevel, info->maxPicAverageLightLevel,
             info->transferCharacteristics, info->colorPrimaries, info->matrixCoefficients,
             info->videoFullRange ? "true" : "false");
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "Setting HDR info on separate video player: %s", payload);
    return StarfishMediaAPIs_setHdrInfo(split->api, payload);
}

void SS4S_NDL_webOS5_SplitVideoDestroy(SS4S_PlayerContext *context) {
    struct SS4S_NDLSplitVideo *split = context->splitVideo;
    if (split == NULL) {
        return;
    }
    SS4S_NDL_webOS5_SplitVideoUnload(context);
    StarfishMediaAPIs_destroy(split->api);
    if (split->windowId[0] != '\0') {
        SDL_webOSDestroyExportedWindow(split->windowId);
    }
    free(split);
    context->splitVideo = NULL;
}

static void LoadCallback(int type, int64_t numValue, const char *strValue, void *data) {
    struct SS4S_NDLSplitVideo *split = data;
    switch (type) {
        case STARFISH_EVENT_STR_STATE_UPDATE_LOADCOMPLETED: {
            SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "Separate video player loaded");
            StarfishMediaAPIs_play(split->api);
            break;
        }
        case STARFISH_EVENT_STR_STATE_UPDATE_UNLOADCOMPLETED: {
            SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "Separate video player unloaded");
            break;
        }
        case STARFISH_EVENT_INT_ERROR:
        case STARFISH_EVENT_STR_ERROR: {
            SS4S_NDL_webOS5_Log(SS4S_LogLevelWarn, "NDL", "Separate video player error %lld: %s",
                                (long long) numValue, type == STARFISH_EVENT_STR_ERROR && strValue ? strValue : "");
            break;
        }
        case STARFISH_EVENT_DROPPED_FRAME: {
            SS4S_NDL_webOS5_Log(SS4S_LogLevelWarn, "NDL", "Separate video player dropped frame");
            break;
        }
        default:
            break;
    }
}

static const char *VideoCodecName(NDL_VIDEO_TYPE type) {
    switch (type) {
        case NDL_VIDEO_TYPE_H264:
            return "H264";
        case NDL_VIDEO_TYPE_H265:
            return "H265";
        case NDL_VIDEO_TYPE_VP9:
            return "VP9";
        case NDL_VIDEO_TYPE_AV1:
            return "AV1";
        default:
            return NULL;
    }
}

static uint64_t GetTimeUs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000 + (uint64_t) ts.tv_nsec / 1000;
}
