#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "ss4s/player.h"

/** Token returned by BeginFrame when no frame was recorded; EndFrame ignores it. */
#define SS4S_VIDEO_STATS_NO_TOKEN UINT32_MAX

typedef uint32_t (SS4S_VideoStatsBeginFrameFunction)(SS4S_Player *player);

typedef void(SS4S_VideoStatsEndFrameFunction)(SS4S_Player *player, uint32_t beginFrameResult);

typedef void(SS4S_VideoStatsReportFrameFunction)(SS4S_Player *player, uint32_t frameLatencyUs);

/** Whether the app currently wants video stats. Modules should skip stats work when this returns false. */
typedef bool (SS4S_VideoStatsIsEnabledFunction)(SS4S_Player *player);

#ifdef __cplusplus
}
#endif