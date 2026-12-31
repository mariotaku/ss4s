/*
 * A decoder thread can report a frame before driver->Open has returned, or while driver->Close is still running. The
 * stats counter has no buffer then, so the report must be dropped.
 */

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <dlfcn.h>
#include <stdint.h>

#include "ss4s.h"
#include "library.h"
#include "test_driver_module.h"

static int HookRuns;

static void ReportFrames(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    lib->VideoStats.ReportFrame(player, 99999);
    uint32_t token = lib->VideoStats.BeginFrame(player);
    assert(token == SS4S_VIDEO_STATS_NO_TOKEN);
    lib->VideoStats.EndFrame(player, token);
    HookRuns++;
}

int main(int argc, char *argv[]) {
    void *module = dlopen(TEST_DRIVER_MODULE, RTLD_NOW);
    assert(module != NULL);
    SS4S_TestDriverHooks *hooks = dlsym(module, "SS4S_TestDriver");
    assert(hooks != NULL);
    hooks->videoOpen = ReportFrames;
    hooks->videoClose = ReportFrames;

    SS4S_Config config = {.videoDriver = "test-driver"};
    SS4S_Init(argc, argv, &config);
    SS4S_PostInit(argc, argv);
    SS4S_Player *player = SS4S_PlayerOpen();
    assert(player != NULL);
    assert(SS4S_VideoStatsIsEnabled(player));

    SS4S_VideoInfo info = {.codec = SS4S_VIDEO_H264, .width = 1920, .height = 1080,
                           .frameRateNumerator = 60, .frameRateDenominator = 1};
    /* Twice, as the second Open starts from a counter that Close has emptied */
    for (int i = 0; i < 2; i++) {
        SS4S_VideoOpenResult openResult = SS4S_PlayerVideoOpen(player, &info);
        assert(openResult == SS4S_VIDEO_OPEN_OK);

        int latency = 0;
        bool hasLatency = SS4S_PlayerGetVideoLatency(player, 0, &latency);
        assert(!hasLatency);
        /* The average skips the newest sample, so report two */
        SS4S_VideoStatsReportFrame(player, 1234);
        SS4S_VideoStatsReportFrame(player, 1234);
        hasLatency = SS4S_PlayerGetVideoLatency(player, 0, &latency);
        assert(hasLatency && latency == 1234);
        uint32_t token = SS4S_VideoStatsBeginFrame(player);
        assert(token != SS4S_VIDEO_STATS_NO_TOKEN);
        SS4S_VideoStatsEndFrame(player, token);

        bool closed = SS4S_PlayerVideoClose(player);
        assert(closed);
    }
    assert(HookRuns == 4);

    SS4S_PlayerClose(player);
    SS4S_Quit();
    dlclose(module);
    return 0;
}
