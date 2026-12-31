#pragma once

#include "video.h"
#include "audio.h"

#ifndef SS4S_MODAPI_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>

typedef struct SS4S_Player SS4S_Player;

typedef struct SS4S_PlayerInfo {
    struct {
        bool enabled;
        const char *module;
        SS4S_AudioCapabilities capabilities;
    } audio;
    struct {
        bool enabled;
        const char *module;
        SS4S_VideoCapabilities capabilities;
    } video;
    int viewportWidth, viewportHeight;
} SS4S_PlayerInfo;

SS4S_Player *SS4S_PlayerOpen();

/**
 * Destroy the player. Video and audio that are still open are closed first. No other call may be using the player any
 * more.
 * @param player Player instance
 */
void SS4S_PlayerClose(SS4S_Player *player);

/**
 * If audio module and video module is the same, ask it to start playing only when both are opened.
 * @param player Player instance
 * @param value Preferred option
 */
void SS4S_PlayerSetWaitAudioVideoReady(SS4S_Player *player, bool value);

bool SS4S_PlayerGetInfo(SS4S_Player *player, SS4S_PlayerInfo *info);

void SS4S_PlayerSetUserdata(SS4S_Player *player, void *userdata);

void SS4S_PlayerSetViewportSize(SS4S_Player *player, int width, int height);

void *SS4S_PlayerGetUserdata(SS4S_Player *player);

bool SS4S_PlayerGetVideoLatency(SS4S_Player *player, int avgIntervalUs, int *latencyUs);

/**
 * Tell the library whether the app wants video stats (see SS4S_PlayerGetVideoLatency). Modules skip stats work
 * while disabled. Enabled by default. Safe to call from any thread.
 */
void SS4S_PlayerSetVideoStatsEnabled(SS4S_Player *player, bool enabled);

#ifdef __cplusplus
}
#endif

#endif // SS4S_MODAPI_H
