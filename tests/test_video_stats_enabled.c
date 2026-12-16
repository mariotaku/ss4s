/* The app can switch video stats off; the library-side hooks must then record nothing. */

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "ss4s.h"
#include "library.h"

int main(int argc, char *argv[]) {
    SS4S_Config config = {.audioDriver = NULL, .videoDriver = "dummy"};
    SS4S_Init(argc, argv, &config);
    SS4S_PostInit(argc, argv);

    SS4S_Player *player = SS4S_PlayerOpen();
    assert(player != NULL);
    assert(SS4S_VideoStatsIsEnabled(player)); // enabled by default
    SS4S_LibraryContext lib = {.VideoStats = {.IsEnabled = SS4S_VideoStatsIsEnabled}};
    assert(SS4S_LibraryVideoStatsEnabled(&lib, player));

    SS4S_VideoInfo info = {.codec = SS4S_VIDEO_H264, .width = 1920, .height = 1080,
                           .frameRateNumerator = 60, .frameRateDenominator = 1};
    SS4S_VideoOpenResult openResult = SS4S_PlayerVideoOpen(player, &info);
    if (openResult != SS4S_VIDEO_OPEN_OK) {
        // No usable video driver in this environment: skip, like the other driver-dependent tests.
        SS4S_PlayerClose(player);
        SS4S_Quit();
        return 127;
    }

    int latency = 0;
    bool hasLatency = SS4S_PlayerGetVideoLatency(player, 0, &latency);
    assert(!hasLatency);
    // The average skips the newest sample (existing behaviour), so report two
    SS4S_VideoStatsReportFrame(player, 1234);
    SS4S_VideoStatsReportFrame(player, 1234);
    hasLatency = SS4S_PlayerGetVideoLatency(player, 0, &latency);
    assert(hasLatency && latency == 1234);

    // Enabling while already enabled keeps the samples
    SS4S_PlayerSetVideoStatsEnabled(player, true);
    hasLatency = SS4S_PlayerGetVideoLatency(player, 0, &latency);
    assert(hasLatency && latency == 1234);

    uint32_t pending = SS4S_VideoStatsBeginFrame(player);
    assert(pending != SS4S_VIDEO_STATS_NO_TOKEN);
    SS4S_PlayerSetVideoStatsEnabled(player, false);
    size_t sizeWhenDisabled = player->stats.video.size;
    size_t indexWhenDisabled = player->stats.video.index;

    // Disabled callbacks must complete even while the non-recursive player mutex is held.
    SS4S_MutexLock(player->mutex);
    assert(!SS4S_VideoStatsIsEnabled(player));
    assert(!SS4S_LibraryVideoStatsEnabled(&lib, player));
    uint32_t token = SS4S_VideoStatsBeginFrame(player);
    assert(token == SS4S_VIDEO_STATS_NO_TOKEN);
    SS4S_VideoStatsEndFrame(player, token);
    SS4S_VideoStatsEndFrame(player, pending);
    // Report twice: the average skips the newest sample, so one report would not show up anyway
    SS4S_VideoStatsReportFrame(player, 99999);
    SS4S_VideoStatsReportFrame(player, 99999);
    // Nothing recorded while off
    assert(player->stats.video.size == sizeWhenDisabled && player->stats.video.index == indexWhenDisabled);
    SS4S_MutexUnlock(player->mutex);

    // Switching back on drops the samples from before it was switched off
    SS4S_PlayerSetVideoStatsEnabled(player, true);
    hasLatency = SS4S_PlayerGetVideoLatency(player, 0, &latency);
    assert(!hasLatency);
    SS4S_VideoStatsReportFrame(player, 4321);
    SS4S_VideoStatsReportFrame(player, 4321);
    hasLatency = SS4S_PlayerGetVideoLatency(player, 0, &latency);
    assert(hasLatency && latency == 4321);
    // The no-token value must be ignored by EndFrame even when enabled again.
    SS4S_VideoStatsEndFrame(player, SS4S_VIDEO_STATS_NO_TOKEN);
    hasLatency = SS4S_PlayerGetVideoLatency(player, 0, &latency);
    assert(hasLatency && latency == 4321);

    // A full-sized context may omit the callback.
    lib.VideoStats.IsEnabled = NULL;
    SS4S_PlayerSetVideoStatsEnabled(player, false);
    assert(SS4S_LibraryVideoStatsEnabled(&lib, player));

    SS4S_PlayerVideoClose(player);
    SS4S_PlayerClose(player);
    SS4S_Quit();
    return 0;
}
