#include <string.h>
#include "ndl_common.h"
#include "highend_check.h"
#include "max_res.h"
#include "render_stats_sampling.h"

static SS4S_VideoOpenResult ReloadWithSize(SS4S_PlayerContext *context, int width, int height);

static uint64_t GetTimeUs();

#ifdef SS4S_NDL_BENCH_STATS
static void LogBenchWindow(SS4S_PlayerContext *context, uint64_t nowUs) {
    SS4S_NdlBenchStats *stats = &context->ndlBenchStats;
    if (!ss4s_ndl_bench_ready(stats, nowUs)) {
        return;
    }
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL",
                        "NDL_BENCH_V2 duration_us=%llu "
                        "play_calls=%u play_failures=%u play_total_us=%llu play_max_us=%llu "
                        "query_calls=%u query_failures=%u query_total_us=%llu query_max_us=%llu",
                        (unsigned long long) (nowUs - stats->windowStartUs),
                        stats->videoPlay.calls, stats->videoPlay.failures,
                        (unsigned long long) stats->videoPlay.totalUs,
                        (unsigned long long) stats->videoPlay.maxUs,
                        stats->renderBuffer.calls, stats->renderBuffer.failures,
                        (unsigned long long) stats->renderBuffer.totalUs,
                        (unsigned long long) stats->renderBuffer.maxUs);
    ss4s_ndl_bench_reset(stats);
}
#endif

static bool GetCapabilities(SS4S_VideoCapabilities *capabilities) {
    capabilities->codecs = SS4S_VIDEO_H264 | SS4S_VIDEO_H265 | SS4S_VIDEO_VP9 | SS4S_VIDEO_AV1;
    capabilities->transform = SS4S_VIDEO_CAP_TRANSFORM_UI_COMPOSITING;
    if (SS4S_webOS_Is_HighEnd_SoC()) {
        capabilities->maxBitrate = 95000;
        capabilities->suggestedBitrate = 45000;
    } else {
        capabilities->maxBitrate = 65000;
        capabilities->suggestedBitrate = 35000;
    }
    capabilities->hdr = true;
    // If fullColorRange is set to true, the video will be displayed with over saturated colors.
    capabilities->fullColorRange = false;
    capabilities->colorSpace = SS4S_VIDEO_CAP_COLORSPACE_BT2020 | SS4S_VIDEO_CAP_COLORSPACE_BT709;
    if (SS4S_webOS_GetMaxVideoResolution(SS4S_VIDEO_H265, &capabilities->maxWidth, &capabilities->maxHeight, NULL)) {
        capabilities->maxWidth = 0;
        capabilities->maxHeight = 0;
    }
    return true;
}

static SS4S_VideoOpenResult OpenVideo(const SS4S_VideoInfo *info, const SS4S_VideoExtraInfo *extraInfo,
                                      SS4S_VideoInstance **instance, SS4S_PlayerContext *context) {
    (void) extraInfo;
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "OpenVideo called");
    pthread_mutex_lock(&SS4S_NDL_webOS5_Lock);
    memset(&context->mediaInfo.video, 0, sizeof(context->mediaInfo.video));
    SS4S_VideoOpenResult result;
    switch (info->codec) {
        case SS4S_VIDEO_H264: {
            context->mediaInfo.video.type = NDL_VIDEO_TYPE_H264;
            break;
        }
        case SS4S_VIDEO_H265: {
            context->mediaInfo.video.type = NDL_VIDEO_TYPE_H265;
            break;
        }
        case SS4S_VIDEO_VP9: {
            context->mediaInfo.video.type = NDL_VIDEO_TYPE_VP9;
            break;
        }
        case SS4S_VIDEO_AV1: {
            context->mediaInfo.video.type = NDL_VIDEO_TYPE_AV1;
            break;
        }
        default:
            result = SS4S_VIDEO_OPEN_UNSUPPORTED_CODEC;
            goto finish;
    }
    context->mediaInfo.video.unknown1 = 0;
    result = ReloadWithSize(context, info->width, info->height);
    if (result != SS4S_VIDEO_OPEN_OK) {
        goto finish;
    }
    *instance = (SS4S_VideoInstance *) context;
    result = SS4S_VIDEO_OPEN_OK;

    finish:
    pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "OpenVideo returned %d", result);
    return result;
}

static SS4S_VideoFeedResult FeedVideo(SS4S_VideoInstance *instance, const unsigned char *data, size_t size,
                                      SS4S_VideoFeedFlags flags) {
    (void) flags;
    SS4S_PlayerContext *context = (void *) instance;
    if (!context->mediaLoaded) {
        return SS4S_VIDEO_FEED_NOT_READY;
    }
    uint64_t pts = SS4S_NDL_webOS5_GetPts(context);
#ifdef SS4S_NDL_BENCH_STATS
    uint64_t playStartUs = GetTimeUs();
#endif
    int rc = NDL_DirectVideoPlay((void *) data, size, (long long) pts);
#ifdef SS4S_NDL_BENCH_STATS
    uint64_t playEndUs = GetTimeUs();
    ss4s_ndl_bench_record(&context->ndlBenchStats, SS4S_NDL_BENCH_VIDEO_PLAY,
                          playEndUs, playEndUs >= playStartUs ? playEndUs - playStartUs : 0,
                          rc != 0);
#endif
    if (rc != 0) {
#ifdef SS4S_NDL_BENCH_STATS
        LogBenchWindow(context, playEndUs);
#endif
        SS4S_NDL_webOS5_Log(SS4S_LogLevelWarn, "NDL", "NDL_DirectVideoPlay returned %d: %s", rc,
                            NDL_DirectMediaGetError());
        return SS4S_VIDEO_FEED_ERROR;
    }
    uint64_t now = GetTimeUs();
#ifdef SS4S_NDL_BENCH_STATS
    uint64_t benchmarkEndUs = now;
#endif
    // Keep the frame interval current while disabled. Only an actual query starts the next 100 ms interval.
    if (context->lastFrameTime > 0 &&
        ndl_should_sample_render_stats(now, context->lastRenderStatsSampleTime) &&
        SS4S_LibraryVideoStatsEnabled(SS4S_NDL_webOS5_Lib, context->player)) {
        context->lastRenderStatsSampleTime = now;
        int renderBufferLength = 0;
#ifdef SS4S_NDL_BENCH_STATS
        uint64_t queryStartUs = GetTimeUs();
#endif
        int queryResult = NDL_DirectVideoGetRenderBufferLength(&renderBufferLength);
#ifdef SS4S_NDL_BENCH_STATS
        uint64_t queryEndUs = GetTimeUs();
        benchmarkEndUs = queryEndUs;
        ss4s_ndl_bench_record(&context->ndlBenchStats, SS4S_NDL_BENCH_RENDER_BUFFER,
                              queryEndUs, queryEndUs >= queryStartUs ? queryEndUs - queryStartUs : 0,
                              queryResult != 0);
#endif
        if (queryResult == 0) {
            float bufLen = renderBufferLength > 0 ? (float) renderBufferLength : 0.5f;
            float latency = bufLen * (float) (now - context->lastFrameTime);
            SS4S_NDL_webOS5_Lib->VideoStats.ReportFrame(context->player, (int) latency);
        }
    }
    context->lastFrameTime = now;
#ifdef SS4S_NDL_BENCH_STATS
    LogBenchWindow(context, benchmarkEndUs);
#endif
    return SS4S_VIDEO_FEED_OK;
}

static bool SizeChanged(SS4S_VideoInstance *instance, int width, int height) {
    pthread_mutex_lock(&SS4S_NDL_webOS5_Lock);
    SS4S_PlayerContext *context = (void *) instance;
    if (width <= 0 || height <= 0) {
        pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
        return false;
    }
    int aspectRatio = width * 100 / height;
    if (context->aspectRatio != aspectRatio) {
        ReloadWithSize(context, width, height);
    }
    pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
    return true;
}

static bool SetHDRInfo(SS4S_VideoInstance *instance, const SS4S_VideoHDRInfo *info) {
    SS4S_PlayerContext *context = (void *) instance;
    pthread_mutex_lock(&SS4S_NDL_webOS5_Lock);
    bool hasHdrInfo = info != NULL, needsReload = context->hasHdrInfo && !hasHdrInfo;
    context->hasHdrInfo = hasHdrInfo;
    if (needsReload) {
        int reloadResult = SS4S_NDL_webOS5_ReloadMedia(context);
        pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
        return reloadResult == 0;
    }
    pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
    if (info == NULL) {
        return true;
    }
    NDL_DIRECTVIDEO_HDR_INFO_T hdrInfo = {
        .displayPrimariesX0 = info->displayPrimariesX.g,
        .displayPrimariesY0 = info->displayPrimariesY.g,
        .displayPrimariesX1 = info->displayPrimariesX.b,
        .displayPrimariesY1 = info->displayPrimariesY.b,
        .displayPrimariesX2 = info->displayPrimariesX.r,
        .displayPrimariesY2 = info->displayPrimariesY.r,
        .whitePointX = info->whitePointX,
        .whitePointY = info->whitePointY,
        .maxDisplayMasteringLuminance = info->maxDisplayMasteringLuminance,
        .minDisplayMasteringLuminance = info->minDisplayMasteringLuminance,
        .maxContentLightLevel = info->maxContentLightLevel,
        .maxPicAverageLightLevel = info->maxPicAverageLightLevel,
        .transferCharacteristics = info->transferCharacteristics,
        .colorPrimaries = info->colorPrimaries,
        .matrixCoeffs = info->matrixCoefficients,
    };
    SS4S_NDL_webOS5_Lib->Log(SS4S_LogLevelInfo, "NDL", "Setting HDR info: "
                                                       "displayPrimariesX=[%d, %d, %d], displayPrimariesY=[%d, %d, %d], "
                                                       "whitePoint=[%d, %d], displayMasteringLuminance=[%d, %d], "
                                                       "maxContentLightLevel=%d, maxPicAverageLightLevel=%d, "
                                                       "transferCharacteristics=%d, colorPrimaries=%d, matrixCoeffs=%d",
                             hdrInfo.displayPrimariesX0, hdrInfo.displayPrimariesX1, hdrInfo.displayPrimariesX2,
                             hdrInfo.displayPrimariesY0, hdrInfo.displayPrimariesY1, hdrInfo.displayPrimariesY2,
                             hdrInfo.whitePointX, hdrInfo.whitePointY,
                             hdrInfo.maxDisplayMasteringLuminance, hdrInfo.minDisplayMasteringLuminance,
                             hdrInfo.maxContentLightLevel, hdrInfo.maxPicAverageLightLevel,
                             hdrInfo.transferCharacteristics, hdrInfo.colorPrimaries, hdrInfo.matrixCoeffs);

    return NDL_DirectVideoSetHDRInfo(hdrInfo) == 0;
}

static void CloseVideo(SS4S_VideoInstance *instance) {
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "CloseVideo called");
    pthread_mutex_lock(&SS4S_NDL_webOS5_Lock);
    SS4S_PlayerContext *context = (void *) instance;
    context->mediaInfo.video.type = 0;
    SS4S_NDL_webOS5_UnloadMedia(context);
    pthread_mutex_unlock(&SS4S_NDL_webOS5_Lock);
}

static SS4S_VideoOpenResult ReloadWithSize(SS4S_PlayerContext *context, int width, int height) {
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "ReloadWithSize(%d, %d) called", width, height);
    context->mediaInfo.video.width = width;
    context->mediaInfo.video.height = height;
    context->aspectRatio = width * 100 / height;

    if (SS4S_NDL_webOS5_ReloadMedia(context) != 0) {
        return SS4S_VIDEO_OPEN_ERROR;
    }
    return SS4S_VIDEO_OPEN_OK;
}

static uint64_t GetTimeUs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000 + (uint64_t) ts.tv_nsec / 1000;
}

const SS4S_VideoDriver SS4S_NDL_webOS5_VideoDriver = {
    .Base = {
        .PostInit = SS4S_NDL_webOS5_Driver_PostInit,
        .Quit = SS4S_NDL_webOS5_Driver_Quit,
    },
    .GetCapabilities = GetCapabilities,
    .Open = OpenVideo,
    .Feed = FeedVideo,
    .SizeChanged = SizeChanged,
    .SetHDRInfo = SetHDRInfo,
    .Close = CloseVideo,
};
