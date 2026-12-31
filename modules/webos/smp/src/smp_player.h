#pragma once

#include "end_of_sequence.h"
#include "ss4s/modapi.h"
#include "smp_video_info.h"
#include <pthread.h>
#include <stdatomic.h>

typedef enum PlayerState {
    SMP_STATE_UNLOADED,
    SMP_STATE_LOADED,
    SMP_STATE_PLAYING,
} PlayerState;

typedef enum FeedResult {
    SMP_FEED_OK,
    SMP_FEED_NOT_READY,
    SMP_FEED_BUFFER_FULL,
    SMP_FEED_NEED_KEYFRAME,
    SMP_FEED_ERROR = -1,
} FeedResult;

struct SS4S_PlayerContext {
    char *appId;
    pthread_mutex_t lock;
    SS4S_Player *player;

    SS4S_AudioInfo audioInfo;
    bool hasAudio;
    SS4S_VideoInfo videoInfo;
    bool hasVideo;
    SS4S_webOS_EndOfSequence endOfSequence;

    PlayerState state;
    uint64_t openTime;
    int aspectRatio;
    bool hdr;
    /** Set by a reload during playback, the new load can only start decoding at a keyframe */
    bool needKeyframe;

    bool waitAudioVideoReady;

    StarfishVideoInfoFilter videoInfoFilter;
    /** Pass on the next video info even if it didn't change. Atomic, because it is set without the lock. */
    atomic_bool videoInfoResend;

    /** NULL, both of them, if creating new ones for a load failed */
    struct StarfishMediaAPIs_C *api;
    struct StarfishResource *res;
    bool loadCalled;

};
extern const SS4S_LibraryContext *StarfishLibContext;

typedef struct StarfishPlayer StarfishPlayer;

bool StarfishPlayerLoadInner(SS4S_PlayerContext *ctx);

bool StarfishPlayerUnloadInner(SS4S_PlayerContext *ctx);

/** Unload and load again in the middle of a stream, with the lock held */
bool StarfishPlayerReloadInner(SS4S_PlayerContext *ctx);

FeedResult StarfishPlayerFeed(SS4S_PlayerContext *ctx, const unsigned char *data, size_t size, int esData,
                              SS4S_VideoFeedFlags flags);

uint64_t StarfishPlayerGetTime();

void StarfishPlayerLock(SS4S_PlayerContext *ctx);

void StarfishPlayerUnlock(SS4S_PlayerContext *ctx);
