#include "smp_player.h"
#include "smp_resource.h"
#include "StarfishMediaAPIs_C.h"

#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <stdio.h>

static void LoadCallback(int type, int64_t numValue, const char *strValue, void *data);

static jvalue_ref MakeLoadPayload(SS4S_PlayerContext *ctx, const SS4S_AudioInfo *audioInfo,
                                  const SS4S_VideoInfo *videoInfo);

static jvalue_ref AudioCreatePcmInfo(const SS4S_AudioInfo *audioInfo);

static jvalue_ref AudioCreateOpusInfo(const SS4S_AudioInfo *audioInfo);

static jvalue_ref AudioCreateAacInfo(const SS4S_AudioInfo *audioInfo);

static jvalue_ref AudioCreateAc3PlusInfo(const SS4S_AudioInfo *audioInfo);

/** Create the LG player objects, replacing any old ones. Both are set afterwards, or neither is. */
static bool CreatePlayerObjects(SS4S_PlayerContext *ctx) {
    if (ctx->api != NULL) {
        StarfishMediaAPIs_destroy(ctx->api);
    }
    ctx->api = StarfishMediaAPIs_create(NULL);
    if (ctx->res != NULL) {
        StarfishResourceDestroy(ctx->res);
        ctx->res = NULL;
    }
    if (ctx->api == NULL) {
        StarfishLibContext->Log(SS4S_LogLevelError, "SMP", "Failed to instantiate media APIs");
        return false;
    }
    ctx->res = StarfishResourceCreate(ctx->appId);
    if (ctx->res == NULL) {
        StarfishLibContext->Log(SS4S_LogLevelError, "SMP", "Failed to allocate resource");
        StarfishMediaAPIs_destroy(ctx->api);
        ctx->api = NULL;
        return false;
    }
    return true;
}

static SS4S_PlayerContext *CreatePlayer(SS4S_Player *player) {
    const char *appId = getenv("APPID");
    if (appId == NULL) {
        return NULL;
    }
    SS4S_PlayerContext *context = calloc(1, sizeof(SS4S_PlayerContext));
    context->appId = strdup(appId);
    pthread_mutex_init(&context->lock, NULL);
    context->player = player;

    if (!CreatePlayerObjects(context)) {
        free(context->appId);
        pthread_mutex_destroy(&context->lock);
        free(context);
        return NULL;
    }
    context->state = SMP_STATE_UNLOADED;
    return context;
}

static void DestroyPlayer(SS4S_PlayerContext *context) {
    pthread_mutex_lock(&context->lock);
    if (context->api != NULL) {
        StarfishMediaAPIs_destroy(context->api);
    }
    if (context->res != NULL) {
        StarfishResourceDestroy(context->res);
    }
    StarfishVideoInfoReset(&context->videoInfoFilter);
    free(context->appId);
    SS4S_webOS_EndOfSequenceFree(&context->endOfSequence);
    pthread_mutex_unlock(&context->lock);
    pthread_mutex_destroy(&context->lock);
    free(context);
}

static void SetWaitAudioVideoReady(SS4S_PlayerContext *context, bool wait) {
    context->waitAudioVideoReady = wait;
}

bool StarfishPlayerLoadInner(SS4S_PlayerContext *ctx) {
    if (ctx->state != SMP_STATE_UNLOADED) {
        StarfishLibContext->Log(SS4S_LogLevelError, "SMP", "Media already loaded");
        return false;
    }
    bool result = false;
#ifdef SS4S_SMP_NEW_PLAYER_PER_LOAD
    // On webOS 3 and 4, objects that loaded before send no video info for the next media, so it stays muted on webOS 3
    if (ctx->loadCalled && !CreatePlayerObjects(ctx)) {
        return false;
    }
#endif
    StarfishVideoInfoReset(&ctx->videoInfoFilter);
    StarfishMediaAPIs_notifyForeground(ctx->api);
    StarfishResourceSetMediaId(ctx->res, StarfishMediaAPIs_getMediaID(ctx->api));
    SS4S_webOS_EndOfSequenceInit(&ctx->endOfSequence);

    jvalue_ref payload = MakeLoadPayload(ctx, ctx->hasAudio ? &ctx->audioInfo : NULL,
                                         ctx->hasVideo ? &ctx->videoInfo : NULL);
    const char *payload_str = jvalue_stringify(payload);
    StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP", "Load(payload=%s)", payload_str);
    // The media's time starts at 0 on every load, so the pts of the fed data has to as well
    ctx->openTime = StarfishPlayerGetTime();
    ctx->loadCalled = true;
    if (StarfishMediaAPIs_load(ctx->api, payload_str, LoadCallback, ctx)) {
        result = true;
        StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP", "Media loaded");
        ctx->state = SMP_STATE_LOADED;
        StarfishResourcePostLoad(ctx->res, &ctx->videoInfo);
    } else {
        StarfishLibContext->Log(SS4S_LogLevelError, "SMP", "Media load failed");
    }
    j_release(&payload);
    return result;
}

bool StarfishPlayerUnloadInner(SS4S_PlayerContext *ctx) {
    PlayerState state = ctx->state;
    if (state != SMP_STATE_LOADED && state != SMP_STATE_PLAYING) {
        return false;
    }
    ctx->state = SMP_STATE_UNLOADED;
    if (state == SMP_STATE_PLAYING) {
        StarfishMediaAPIs_pushEOS(ctx->api);
    }
    StarfishMediaAPIs_unload(ctx->api);
    StarfishResourcePostUnload(ctx->res);
    return true;
}

bool StarfishPlayerReloadInner(SS4S_PlayerContext *ctx) {
    StarfishPlayerUnloadInner(ctx);
    ctx->needKeyframe = true;
    return StarfishPlayerLoadInner(ctx);
}

FeedResult StarfishPlayerFeed(SS4S_PlayerContext *ctx, const unsigned char *data, size_t size, int esData,
                              SS4S_VideoFeedFlags flags) {
    StarfishPlayerLock(ctx);
    if (ctx->state == SMP_STATE_UNLOADED && ctx->waitAudioVideoReady) {
        StarfishPlayerUnlock(ctx);
        return SMP_FEED_OK;
    }
    if (ctx->state == SMP_STATE_UNLOADED) {
        StarfishPlayerUnlock(ctx);
        return SMP_FEED_NOT_READY;
    }
    bool video = esData == 1;
    if (video && ctx->needKeyframe && !(flags & SS4S_VIDEO_FEED_DATA_KEYFRAME)) {
        StarfishPlayerUnlock(ctx);
        return SMP_FEED_NEED_KEYFRAME;
    }
    // H.264 doesn't get any faster from this with SMP
    if ((flags & SS4S_VIDEO_FEED_DATA_FRAME_END) && ctx->videoInfo.codec == SS4S_VIDEO_H265) {
        data = SS4S_webOS_EndOfSequenceAppend(&ctx->endOfSequence, ctx->videoInfo.codec, data, &size);
    }
    char payload[256], result[256];
    uint64_t diff = StarfishPlayerGetTime() - ctx->openTime;
    snprintf(payload, sizeof(payload), "{\"bufferAddr\":\"%p\",\"bufferSize\":%u,\"pts\":%llu,\"esData\":%d}",
             data, size, diff, esData);
    StarfishMediaAPIs_feed(ctx->api, payload, result, 256);
    if (strstr(result, "Ok") == NULL) {
        StarfishPlayerUnlock(ctx);
        if (strstr(result, "BufferFull") != NULL) {
            return SMP_FEED_BUFFER_FULL;
        }
        return SMP_FEED_ERROR;
    }
    if (video) {
        ctx->needKeyframe = false;
    }
    if (ctx->state == SMP_STATE_LOADED) {
        ctx->state = SMP_STATE_PLAYING;
        StarfishResourceStartPlaying(ctx->res);
    }
    StarfishPlayerUnlock(ctx);
    return SMP_FEED_OK;
}

uint64_t StarfishPlayerGetTime() {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec * 1000000000LL + now.tv_nsec);
}

void StarfishPlayerLock(SS4S_PlayerContext *ctx) {
    pthread_mutex_lock(&ctx->lock);
}

void StarfishPlayerUnlock(SS4S_PlayerContext *ctx) {
    pthread_mutex_unlock(&ctx->lock);
}


static void PassOnVideoInfo(SS4S_PlayerContext *ctx, const char *info) {
    if (!StarfishResourceSetMediaVideoData(ctx->res, info, ctx->hdr)) {
        StarfishVideoInfoForget(&ctx->videoInfoFilter);
    }
}

static void LoadCallback(int type, int64_t numValue, const char *strValue, void *data) {
    SS4S_PlayerContext *ctx = data;
    switch (type) {
        case STARFISH_EVENT_FRAMEREADY: {
            StarfishPlayerLock(ctx);
            if (ctx->state == SMP_STATE_PLAYING && SS4S_LibraryVideoStatsEnabled(StarfishLibContext, ctx->player)) {
                uint64_t ptsNow = StarfishPlayerGetTime() - ctx->openTime;
                StarfishLibContext->VideoStats.ReportFrame(ctx->player, (ptsNow - numValue) / 1000);
            }
            // No more video info may come, so pass on a held back frame rate from here, which runs regularly in playback
            if (ctx->state == SMP_STATE_PLAYING && ctx->videoInfoFilter.pending != NULL) {
                char *info = StarfishVideoInfoTakePending(&ctx->videoInfoFilter, StarfishPlayerGetTime());
                if (info != NULL) {
                    PassOnVideoInfo(ctx, info);
                    free(info);
                }
            }
            StarfishPlayerUnlock(ctx);
            break;
        }
        case STARFISH_EVENT_STR_ERROR:
            StarfishLibContext->Log(SS4S_LogLevelWarn, "SMP",
                                    "LoadCallback STARFISH_EVENT_STR_ERROR, numValue: %lld, strValue: %p\n",
                                    numValue, strValue);
            break;
        case STARFISH_EVENT_INT_ERROR: {
            StarfishLibContext->Log(SS4S_LogLevelWarn, "SMP",
                                    "LoadCallback STARFISH_EVENT_INT_ERROR, numValue: %lld, strValue: %p\n",
                                    numValue, strValue);
            break;
        }
        case STARFISH_EVENT_INT_NUM_PROGRAM: {
            StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP", "LoadCallback STARFISH_EVENT_INT_NUM_PROGRAM %lld\n",
                                    numValue);
            break;
        }
        case STARFISH_EVENT_INT_NUM_VIDEO_TRACK: {
            StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP",
                                    "LoadCallback STARFISH_EVENT_INT_NUM_VIDEO_TRACK %lld\n", numValue);
            break;
        }
        case STARFISH_EVENT_STR_VIDEO_TRACK_INFO: {
            StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP", "LoadCallback STARFISH_EVENT_STR_VIDEO_TRACK_INFO %s\n",
                                    strValue);
            break;
        }
        case STARFISH_EVENT_INT_NUM_AUDIO_TRACK: {
            StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP",
                                    "LoadCallback STARFISH_EVENT_INT_NUM_AUDIO_TRACK %lld\n", numValue);
            break;
        }
        case STARFISH_EVENT_STR_AUDIO_TRACK_INFO: {
            StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP", "LoadCallback STARFISH_EVENT_STR_AUDIO_TRACK_INFO %s\n",
                                    strValue);
            break;
        }
        case STARFISH_EVENT_STR_RESOURCE_INFO: {
            StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP", "LoadCallback STARFISH_EVENT_STR_RESOURCE_INFO %s\n",
                                    strValue);
            break;
        }
        case STARFISH_EVENT_STR_AUDIO_INFO: {
            StarfishPlayerLock(ctx);
            StarfishResourceSetMediaAudioData(ctx->res, strValue);
            StarfishPlayerUnlock(ctx);
            break;
        }
        case STARFISH_EVENT_INT_BUFFERLOW:
        case STARFISH_EVENT_STR_BUFFERLOW:
            break;
        case STARFISH_EVENT_STR_BUFFERFULL:
            StarfishLibContext->Log(SS4S_LogLevelWarn, "SMP", "LoadCallback STARFISH_EVENT_STR_BUFFERFULL %s",
                                    strValue);
            break;
        case STARFISH_EVENT_STR_STATE_UPDATE_LOADCOMPLETED: {
            StarfishPlayerLock(ctx);
            StarfishResourceLoadCompleted(ctx->res, StarfishMediaAPIs_getMediaID(ctx->api));
            StarfishMediaAPIs_play(ctx->api);
            StarfishPlayerUnlock(ctx);
            if (ctx->audioInfo.codec == SS4S_AUDIO_PCM_S16LE) {
                unsigned short empty_buf[8] = {0};
                int numChannels = ctx->audioInfo.numOfChannels;
                size_t size = numChannels * sizeof(unsigned short);
                StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP", "Playing empty PCM audio frame (%u bytes)", size);
                StarfishPlayerFeed(ctx, (unsigned char *) empty_buf, size, 2, SS4S_VIDEO_FEED_DATA_NONE);
            }
            break;
        }
        case STARFISH_EVENT_STR_STATE_UPDATE_UNLOADCOMPLETED: {
            StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP",
                                    "LoadCallback STARFISH_EVENT_STR_STATE_UPDATE_UNLOADCOMPLETED\n");
            break;
        }
        case STARFISH_EVENT_STR_STATE_UPDATE_PLAYING:
            // Video info from before this point may have come too early for the TV, so let the next one through.
            // Don't lock here, this may be called from StarfishMediaAPIs_play, which runs with the lock held.
            atomic_store(&ctx->videoInfoResend, true);
            break;
        case STARFISH_EVENT_STR_VIDEO_INFO: {
            StarfishPlayerLock(ctx);
            if (atomic_exchange(&ctx->videoInfoResend, false)) {
                StarfishVideoInfoForget(&ctx->videoInfoFilter);
            }
            // The TV sends this again each time the measured frame rate moves, about 3 to 5 times a second. On webOS 4
            // each one passed on makes it write a setting to its database, while Feed waits for the lock.
            if (StarfishVideoInfoChanged(&ctx->videoInfoFilter, strValue, StarfishPlayerGetTime())) {
                PassOnVideoInfo(ctx, strValue);
            }
            StarfishPlayerUnlock(ctx);
            break;
        }
        case STARFISH_EVENT_INT_SVP_VDEC_READY:
            break;
        case STARFISH_EVENT_DROPPED_FRAME: {
            StarfishLibContext->Log(SS4S_LogLevelWarn, "SMP",
                                    "LoadCallback STARFISH_EVENT_DROPPED_FRAME, numValue: %lld, strValue: %p\n",
                                    numValue, strValue);
            break;
        }
        case STARFISH_EVENT_RENDERED_FRAME:
            break;
        default:
            StarfishLibContext->Log(SS4S_LogLevelInfo, "SMP", "LoadCallback unhandled 0x%02x\n", type);
            break;
    }
}

static inline jvalue_ref CreateMinMax(int minimum, int maximum) {
    return jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("minimum"), jnumber_create_i32(minimum)),
        jkeyval(J_CSTR_TO_JVAL("maximum"), jnumber_create_i32(maximum)),
        J_END_OBJ_DECL
    );
}

jvalue_ref MakeLoadPayload(SS4S_PlayerContext *ctx, const SS4S_AudioInfo *audioInfo,
                           const SS4S_VideoInfo *videoInfo) {
    const char *audioCodec = NULL, *videoCodec = NULL;
    if (audioInfo != NULL) {
        audioCodec = StarfishAudioCodecName(audioInfo->codec);
        if (audioCodec == NULL) {
            return NULL;
        }
    }
    if (videoInfo != NULL) {
        videoCodec = StarfishVideoCodecName(videoInfo->codec);
        if (videoCodec == NULL) {
            return NULL;
        }
    }
    jvalue_ref codec = jobject_create();
    jvalue_ref contents = jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("codec"), codec),
        jkeyval(J_CSTR_TO_JVAL("esInfo"), jobject_create_var(
            jkeyval(J_CSTR_TO_JVAL("pauseAtDecodeTime"), jboolean_create(true)),
            jkeyval(J_CSTR_TO_JVAL("ptsToDecode"), jnumber_create_i64(0)),
            jkeyval(J_CSTR_TO_JVAL("seperatedPTS"), jboolean_create(true)),
            J_END_OBJ_DECL
        )),
        jkeyval(J_CSTR_TO_JVAL("format"), J_CSTR_TO_JVAL("RAW")),
        jkeyval(J_CSTR_TO_JVAL("provider"), J_CSTR_TO_JVAL("Chrome")),
        J_END_OBJ_DECL
    );
    if (videoInfo) {
        jobject_set(codec, J_CSTR_TO_BUF("video"), jstring_create(videoCodec));
    }
    if (audioInfo) {
        jobject_set(codec, J_CSTR_TO_BUF("audio"), jstring_create(audioCodec));
        switch (audioInfo->codec) {
            case SS4S_AUDIO_PCM_S16LE: {
                jobject_set(contents, J_CSTR_TO_BUF("pcmInfo"), AudioCreatePcmInfo(audioInfo));
                break;
            }
            case SS4S_AUDIO_OPUS: {
                jobject_set(contents, J_CSTR_TO_BUF("opusInfo"), AudioCreateOpusInfo(audioInfo));
                break;
            }
            case SS4S_AUDIO_AAC: {
                jobject_set(contents, J_CSTR_TO_BUF("aacInfo"), AudioCreateAacInfo(audioInfo));
                break;
            }
            case SS4S_AUDIO_AC3: {
                jobject_set(contents, J_CSTR_TO_BUF("ac3PlusInfo"), AudioCreateAc3PlusInfo(audioInfo));
                break;
            }
            default: {
                break;
            }
        }
    }


    jvalue_ref option = jobject_create();
    jobject_set(option, J_CSTR_TO_BUF("appId"), jstring_create(ctx->appId));
    jobject_set(option, J_CSTR_TO_BUF("externalStreamingInfo"), jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("contents"), contents),
        jkeyval(J_CSTR_TO_JVAL("streamQualityInfo"), jboolean_create(true)),
        jkeyval(J_CSTR_TO_JVAL("audioSync"), jboolean_create(true)),
        jkeyval(J_CSTR_TO_JVAL("streamQualityInfoCorruptedFrame"), jboolean_create(true)),
        jkeyval(J_CSTR_TO_JVAL("streamQualityInfoNonFlushable"), jboolean_create(true)),
        jkeyval(J_CSTR_TO_JVAL("restartStreaming"), jboolean_create(false)),
        jkeyval(J_CSTR_TO_JVAL("bufferingCtrInfo"), jobject_create_var(
            jkeyval(J_CSTR_TO_JVAL("bufferMaxLevel"), jnumber_create_i32(0)),
            jkeyval(J_CSTR_TO_JVAL("bufferMinLevel"), jnumber_create_i32(0)),
            jkeyval(J_CSTR_TO_JVAL("preBufferByte"), jnumber_create_i32(0)),
            jkeyval(J_CSTR_TO_JVAL("qBufferLevelAudio"), jnumber_create_i32(0)),
            jkeyval(J_CSTR_TO_JVAL("qBufferLevelVideo"), jnumber_create_i32(0)),
            /* This affects pipeline appsrc.
             * A very low maximum is meaningless because it only causes the pipeline to discard buffers
             */
            jkeyval(J_CSTR_TO_JVAL("srcBufferLevelAudio"), CreateMinMax(1, 32768)),
            jkeyval(J_CSTR_TO_JVAL("srcBufferLevelVideo"), CreateMinMax(1, 1048576)),
            J_END_OBJ_DECL
        )),
        J_END_OBJ_DECL
    ));
    // Setting contentsType to WEBRTC will reduce video latency significantly,
    // while setting to LIVE will improve audio sync
    jobject_set(option, J_CSTR_TO_BUF("transmission"), jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("contentsType"), J_CSTR_TO_JVAL("WEBRTC")),
        J_END_OBJ_DECL
    ));
    jobject_set(option, J_CSTR_TO_BUF("needAudio"), jboolean_create(false));
    // When queryPosition is set to true, STARFISH_EVENT_FRAMEREADY will not be sent
    jobject_set(option, J_CSTR_TO_BUF("queryPosition"), jboolean_create(false));
    // Recognized on webOS 5+, doesn't seem to have any effect
    jobject_set(option, J_CSTR_TO_BUF("lowDelayMode"), jboolean_create(true));

    if (videoInfo) {
        int frameRate = 6000;
        if (videoInfo->frameRateNumerator != 0 && videoInfo->frameRateDenominator != 0) {
            frameRate = videoInfo->frameRateNumerator * 100 / videoInfo->frameRateDenominator;
        }
        jobject_set(option, J_CSTR_TO_BUF("adaptiveStreaming"), jobject_create_var(
            jkeyval(J_CSTR_TO_JVAL("audioOnly"), jboolean_create(false)),
            jkeyval(J_CSTR_TO_JVAL("maxWidth"), jnumber_create_i32(videoInfo->width)),
            jkeyval(J_CSTR_TO_JVAL("maxHeight"), jnumber_create_i32(videoInfo->height)),
            jkeyval(J_CSTR_TO_JVAL("maxFrameRate"), jnumber_create_f64(frameRate / 100.0)),
            J_END_OBJ_DECL
        ));
    }

    jvalue_ref arg = jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("mediaTransportType"), J_CSTR_TO_JVAL("BUFFERSTREAM")),
        jkeyval(J_CSTR_TO_JVAL("option"), option),
        J_END_OBJ_DECL
    );
    StarfishResourcePopulateLoadPayload(ctx->res, arg, ctx->hasAudio ? &ctx->audioInfo : NULL,
                                        ctx->hasVideo ? &ctx->videoInfo : NULL);
    return jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("args"), jarray_create_var(NULL, arg, J_END_ARRAY_DECL)),
        J_END_OBJ_DECL
    );
}

jvalue_ref AudioCreatePcmInfo(const SS4S_AudioInfo *audioInfo) {
    const char *channelMode = "stereo";
    if (audioInfo->numOfChannels == 1) {
        channelMode = "mono";
    } else if (audioInfo->numOfChannels == 6) {
        channelMode = "6-channel";
    }
    return jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("channelMode"), j_cstr_to_jval(channelMode)),
        jkeyval(J_CSTR_TO_JVAL("format"), j_cstr_to_jval("S16LE")),
        jkeyval(J_CSTR_TO_JVAL("sampleRate"), jnumber_create_f64(audioInfo->sampleRate / 1000.0)),
        jkeyval(J_CSTR_TO_JVAL("bitsPerSample"), jnumber_create_i32(16)),
        jkeyval(J_CSTR_TO_JVAL("layout"), j_cstr_to_jval("interleaved")),
        J_END_OBJ_DECL
    );
}

jvalue_ref AudioCreateOpusInfo(const SS4S_AudioInfo *audioInfo) {
    jvalue_ref info = jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("channels"), jnumber_create_i32(audioInfo->numOfChannels)),
        jkeyval(J_CSTR_TO_JVAL("sampleRate"), jnumber_create_f64(audioInfo->sampleRate / 1000.0)),
        J_END_OBJ_DECL
    );
    if (audioInfo->codecData && audioInfo->codecDataLen > 0) {
        gchar *encoded = g_base64_encode(audioInfo->codecData, audioInfo->codecDataLen);
        jvalue_ref streamHeader = jstring_create(encoded);
        g_free(encoded);
        jobject_set(info, J_CSTR_TO_BUF("streamHeader"), streamHeader);
    }
    return info;
}

jvalue_ref AudioCreateAacInfo(const SS4S_AudioInfo *audioInfo) {
    return jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("channels"), jnumber_create_i32(audioInfo->numOfChannels)),
        jkeyval(J_CSTR_TO_JVAL("format"), j_cstr_to_jval("adts")),
        jkeyval(J_CSTR_TO_JVAL("frequency"), jnumber_create_i32(audioInfo->sampleRate / 1000)),
        jkeyval(J_CSTR_TO_JVAL("profile"), jnumber_create_i32(2)),
        J_END_OBJ_DECL
    );
}

jvalue_ref AudioCreateAc3PlusInfo(const SS4S_AudioInfo *audioInfo) {
    return jobject_create_var(
        jkeyval(J_CSTR_TO_JVAL("channels"), jnumber_create_i32(audioInfo->numOfChannels)),
        jkeyval(J_CSTR_TO_JVAL("frequency"), jnumber_create_i32(audioInfo->sampleRate / 1000)),
        J_END_OBJ_DECL
    );
}

const SS4S_PlayerDriver StarfishPlayerDriver = {
    .Create = CreatePlayer,
    .Destroy = DestroyPlayer,
    .SetWaitAudioVideoReady = SetWaitAudioVideoReady,
    .SharedPipeline = true,
};
