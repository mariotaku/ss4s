#pragma once

#include <stdbool.h>
#include "ss4s/modapi.h"
#include "stats.h"
#include "video_stats_flag.h"
#include "mutex.h"
#include "feed_guard.h"

struct SS4S_Player {
    struct {
        SS4S_PlayerContext *audio;
        SS4S_PlayerContext *video;
    } context;
    SS4S_FeedGuard audio_guard;
    SS4S_FeedGuard video_guard;
    void *userdata;
    int viewportWidth, viewportHeight;
    SS4S_Mutex *mutex;
    struct {
        SS4S_StatsCounter video;
        SS4S_VideoStatsFlag videoEnabled;
    } stats;
};

const SS4S_AudioDriver *SS4S_GetAudioDriver();

const SS4S_VideoDriver *SS4S_GetVideoDriver();

const SS4S_PlayerDriver *SS4S_GetAudioPlayerDriver();

const SS4S_PlayerDriver *SS4S_GetVideoPlayerDriver();

static inline bool SS4S_PlayerHasSharedPipeline(const SS4S_Player *player) {
    return player->context.video != NULL && player->context.video == player->context.audio &&
           SS4S_GetVideoPlayerDriver()->SharedPipeline;
}

uint32_t SS4S_VideoStatsBeginFrame(SS4S_Player *player);

void SS4S_VideoStatsEndFrame(SS4S_Player *player, uint32_t beginFrameResult);

bool SS4S_VideoStatsIsEnabled(SS4S_Player *player);

void SS4S_VideoStatsReportFrame(SS4S_Player *player, uint32_t latencyUs);
