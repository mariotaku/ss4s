#include "ndl_common.h"
#include "max_res.h"

#include <string.h>

/*
 * NDL_DirectVideoClose joins the thread that runs VideoCallback, so the callback must never wait for a lock that is held
 * during that call. SS4S_NDL_webOS4_Lock is, because it serializes the NDL calls. CurrentContext has its own lock instead,
 * which is only held for a moment and never while calling NDL.
 */
static pthread_mutex_t CurrentContextLock = PTHREAD_MUTEX_INITIALIZER;
static const SS4S_PlayerContext *CurrentContext = NULL;

static void SetCurrentContext(const SS4S_PlayerContext *context);

static void FitVideo(const NDL_DIRECTVIDEO_DATA_INFO_T *info);

static void VideoCallback(unsigned long long userdata);

static bool GetCapabilities(SS4S_VideoCapabilities *capabilities) {
    capabilities->codecs = SS4S_VIDEO_H264;
    capabilities->transform = SS4S_VIDEO_CAP_TRANSFORM_UI_COMPOSITING;
    capabilities->maxBitrate = 65000;
    capabilities->suggestedBitrate = 35000;
    capabilities->colorSpace = SS4S_VIDEO_CAP_COLORSPACE_BT709;
    capabilities->fullColorRange = false;
    if (SS4S_webOS_GetMaxVideoResolution(SS4S_VIDEO_H265, &capabilities->maxWidth, &capabilities->maxHeight, NULL)) {
        capabilities->maxWidth = 0;
        capabilities->maxHeight = 0;
    }
    return true;
}

static SS4S_VideoOpenResult OpenVideo(const SS4S_VideoInfo *info, const SS4S_VideoExtraInfo *extraInfo,
                                      SS4S_VideoInstance **instance, SS4S_PlayerContext *context) {
    (void) extraInfo;
    pthread_mutex_lock(&SS4S_NDL_webOS4_Lock);
    SS4S_VideoOpenResult result;
    if (info->codec != SS4S_VIDEO_H264) {
        result = SS4S_VIDEO_OPEN_UNSUPPORTED_CODEC;
        goto finish;
    }
    context->videoInfo.width = info->width;
    context->videoInfo.height = info->height;
    context->aspectRatio = info->width * 100 / info->height;
    SS4S_webOS_EndOfSequenceInit(&context->endOfSequence);

    if (NDL_DirectVideoOpen(&context->videoInfo) != 0) {
        result = SS4S_VIDEO_OPEN_ERROR;
        goto finish;
    }
    NDL_DirectVideoSetCallback(VideoCallback);
    context->videoOpened = true;
    FitVideo(&context->videoInfo);
    *instance = (SS4S_VideoInstance *) context;
    SetCurrentContext(context);
    result = SS4S_VIDEO_OPEN_OK;

    finish:
    pthread_mutex_unlock(&SS4S_NDL_webOS4_Lock);
    return result;
}

static SS4S_VideoFeedResult FeedVideo(SS4S_VideoInstance *instance, const unsigned char *data, size_t size,
                                      SS4S_VideoFeedFlags flags) {
    SS4S_PlayerContext *context = (SS4S_PlayerContext *) instance;
    if (!context->videoOpened) {
        return SS4S_VIDEO_FEED_NOT_READY;
    }
    unsigned long long userDataParam = SS4S_VIDEO_STATS_NO_TOKEN;
    if (SS4S_LibraryVideoStatsEnabled(SS4S_NDL_webOS4_LibContext, context->player)) {
        pthread_mutex_lock(&SS4S_NDL_webOS4_Lock);
        userDataParam = SS4S_NDL_webOS4_LibContext->VideoStats.BeginFrame(context->player);
        pthread_mutex_unlock(&SS4S_NDL_webOS4_Lock);
    }
    if (flags & SS4S_VIDEO_FEED_DATA_FRAME_END) {
        data = SS4S_webOS_EndOfSequenceAppend(&context->endOfSequence, SS4S_VIDEO_H264, data, &size);
    }
    int rc = NDL_DirectVideoPlayWithCallback((void *) data, size, userDataParam);
    if (rc != 0) {
        return SS4S_VIDEO_FEED_ERROR;
    }
    return SS4S_VIDEO_FEED_OK;
}

static bool SizeChanged(SS4S_VideoInstance *instance, int width, int height) {
    pthread_mutex_lock(&SS4S_NDL_webOS4_Lock);
    SS4S_PlayerContext *context = (void *) instance;
    if (width <= 0 || height <= 0) {
        pthread_mutex_unlock(&SS4S_NDL_webOS4_Lock);
        return false;
    }
    int aspectRatio = width * 100 / height;
    if (context->aspectRatio != aspectRatio) {
        context->aspectRatio = aspectRatio;
        context->videoInfo.width = width;
        context->videoInfo.height = height;
        if (context->videoOpened) {
            NDL_DirectVideoClose();
        }
        SS4S_NDL_webOS4_Log(SS4S_LogLevelInfo, "NDL", "Reopen video with size %d * %d", width, height);
        if (NDL_DirectVideoOpen(&context->videoInfo) != 0) {
            SetCurrentContext(NULL);
            context->videoOpened = false;
            pthread_mutex_unlock(&SS4S_NDL_webOS4_Lock);
            return false;
        }
        FitVideo(&context->videoInfo);
    }
    pthread_mutex_unlock(&SS4S_NDL_webOS4_Lock);
    return true;
}

static void CloseVideo(SS4S_VideoInstance *instance) {
    pthread_mutex_lock(&SS4S_NDL_webOS4_Lock);
    SS4S_PlayerContext *context = (void *) instance;
    memset(&context->videoInfo, 0, sizeof(NDL_DIRECTVIDEO_DATA_INFO_T));
    // From here on, callbacks still running are ignored
    SetCurrentContext(NULL);
    if (context->videoOpened) {
        NDL_DirectVideoClose();
    }
    context->videoOpened = false;
    pthread_mutex_unlock(&SS4S_NDL_webOS4_Lock);
}

static void FitVideo(const NDL_DIRECTVIDEO_DATA_INFO_T *info) {
    int scaledHeight = 1920 * info->height / info->width;
    if (scaledHeight == 1080) {
        NDL_DirectVideoSetArea(0, 0, 1920, 1080);
    } else if (scaledHeight < 1080) {
        NDL_DirectVideoSetArea(0, (1080 - scaledHeight) / 2, 1920, scaledHeight);
    } else {
        int scaledWidth = 1920 * 1080 / scaledHeight;
        NDL_DirectVideoSetArea((1920 - scaledWidth) / 2, 0, scaledWidth, 1080);
    }
}

static void SetCurrentContext(const SS4S_PlayerContext *context) {
    pthread_mutex_lock(&CurrentContextLock);
    CurrentContext = context;
    pthread_mutex_unlock(&CurrentContextLock);
}

static void VideoCallback(unsigned long long userdata) {
    if ((uint32_t) userdata == SS4S_VIDEO_STATS_NO_TOKEN) {
        return;
    }
    pthread_mutex_lock(&CurrentContextLock);
    if (CurrentContext) {
        SS4S_NDL_webOS4_LibContext->VideoStats.EndFrame(CurrentContext->player, (uint32_t) userdata);
    }
    pthread_mutex_unlock(&CurrentContextLock);
}

const SS4S_VideoDriver SS4S_NDL_webOS4_VideoDriver = {
    .Base = {
        .Init = SS4S_NDL_webOS4_Driver_Init,
        .Quit = SS4S_NDL_webOS4_Driver_Quit,
    },
    .GetCapabilities = GetCapabilities,
    .Open = OpenVideo,
    .Feed = FeedVideo,
    .SizeChanged = SizeChanged,
    .Close = CloseVideo,
};