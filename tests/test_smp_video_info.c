#undef NDEBUG

#include "smp_video_info.h"

#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define SECOND 1000000000ULL
// Each call is 5 seconds after the last, unless a test says otherwise
#define Changed(filter, info) StarfishVideoInfoChanged(filter, info, now += 5 * SECOND)

#define INFO(width, rate) "{\"video\":{\"width\":" width ",\"frameRate\":" rate ",\"codec\":\"H265\"}}"

static double RateOf(const char *info) {
    return strtod(strstr(info, "\"frameRate\":") + strlen("\"frameRate\":"), NULL);
}

/** 60 and 121.4 in turns, 4 times a second, then silence. TakePending is called 60 times a second. */
static void CheckAlternation(int events) {
    StarfishVideoInfoFilter filter = {0};
    double reported = 0, passed = 0;
    uint64_t rateOnlyTime = 0;
    int lastEvent = (events - 1) * 15;
    for (int frame = 0; frame <= lastEvent + 5 * 60; frame++) {
        uint64_t now = SECOND + frame * SECOND / 60;
        bool rateOnly = false;
        if (frame % 15 == 0 && frame <= lastEvent) {
            const char *info = frame % 30 ? INFO("1920", "121.4") : INFO("1920", "60");
            reported = RateOf(info);
            if (StarfishVideoInfoChanged(&filter, info, now)) {
                passed = reported;
                rateOnly = frame > 0;
            }
        }
        char *pending = StarfishVideoInfoTakePending(&filter, now);
        if (pending != NULL) {
            assert(!rateOnly);
            passed = RateOf(pending);
            rateOnly = true;
            free(pending);
        }
        if (rateOnly) {
            assert(rateOnlyTime == 0 || now - rateOnlyTime >= 5 * SECOND);
            rateOnlyTime = now;
        }
    }
    assert(passed >= reported * 0.95 && passed <= reported * 1.05);
    StarfishVideoInfoReset(&filter);
}

int main(void) {
    StarfishVideoInfoFilter filter = {0};
    uint64_t now = 0;

    assert(Changed(&filter, INFO("1920", "119.98")));
    assert(!Changed(&filter, INFO("1920", "119.98")));
    assert(!Changed(&filter, INFO("1920", "119.99")));
    assert(!Changed(&filter, INFO("1920", " 120")));

    // A real change of the frame rate, in both directions
    assert(Changed(&filter, INFO("1920", "60")));
    assert(!Changed(&filter, INFO("1920", "59.94")));
    assert(Changed(&filter, INFO("1920", "119.98")));

    // At 120 FPS the measured frame rate can jump between two values. Only pass that on every 5 seconds.
    for (int i = 0; i < 19; i++) {
        assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "60"), now + i * SECOND / 4));
        assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "121.4"), now + i * SECOND / 4));
    }
    assert(Changed(&filter, INFO("1920", "60")));
    // Other changes don't wait
    assert(StarfishVideoInfoChanged(&filter, INFO("1280", "60"), now + 1));
    assert(StarfishVideoInfoChanged(&filter, INFO("1920", "119.98"), now + 2));

    // Many small steps add up, because the comparison is with the last one passed on
    assert(!Changed(&filter, INFO("1920", "115")));
    assert(Changed(&filter, INFO("1920", "113")));

    // Anything else, before or after the frame rate
    assert(Changed(&filter, INFO("3840", "113")));
    assert(Changed(&filter, "{\"video\":{\"width\":3840,\"frameRate\":113,\"codec\":\"H264\"}}"));

    // The first measurement can be 0
    assert(Changed(&filter, INFO("3840", "0")));
    assert(!Changed(&filter, INFO("3840", "0")));
    assert(Changed(&filter, INFO("3840", "60")));

    // Without a frame rate, or without a number in it
    assert(Changed(&filter, "{\"video\":{}}"));
    assert(!Changed(&filter, "{\"video\":{}}"));
    assert(Changed(&filter, "{\"frameRate\":null}"));
    assert(!Changed(&filter, "{\"frameRate\":null}"));
    assert(Changed(&filter, "\"frameRate\""));
    assert(!Changed(&filter, NULL));

    // The first rate can be wrong, so the next one doesn't wait. Then 60 and 121.4 in turns, as measured on a TV.
    StarfishVideoInfoForget(&filter);
    assert(StarfishVideoInfoChanged(&filter, INFO("1920", "0"), now));
    assert(StarfishVideoInfoChanged(&filter, INFO("1920", "60"), now + SECOND / 4));
    int passed = 0;
    for (int i = 2; i < 42; i++) {
        passed += StarfishVideoInfoChanged(&filter, i % 2 ? INFO("1920", "60") : INFO("1920", "121.4"),
                                           now + i * SECOND / 4);
    }
    assert(passed == 1 || passed == 2);

    StarfishVideoInfoForget(&filter);
    assert(filter.sent == NULL);
    assert(Changed(&filter, "\"frameRate\""));

    // A rate held back by the 5 seconds is passed on when they are over, even if no other info comes
    StarfishVideoInfoForget(&filter);
    now += 5 * SECOND;
    assert(StarfishVideoInfoChanged(&filter, INFO("1920", "0"), now));
    assert(StarfishVideoInfoChanged(&filter, INFO("1920", "60"), now));
    assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "24"), now + SECOND));
    assert(StarfishVideoInfoTakePending(&filter, now + 5 * SECOND - 1) == NULL);
    char *pending = StarfishVideoInfoTakePending(&filter, now += 5 * SECOND);
    assert(pending != NULL && strcmp(pending, INFO("1920", "24")) == 0);
    free(pending);
    assert(StarfishVideoInfoTakePending(&filter, now + 5 * SECOND) == NULL);
    // It counts as passed on, so the next change waits again
    assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "24"), now + 1));
    assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "60"), now + 2));
    // Unless the rate comes back before the time is up
    assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "23.98"), now + SECOND));
    assert(StarfishVideoInfoTakePending(&filter, now + 5 * SECOND) == NULL);
    // Only the latest one is kept
    assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "60"), now + SECOND));
    assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "50"), now + 2 * SECOND));
    pending = StarfishVideoInfoTakePending(&filter, now += 5 * SECOND);
    assert(pending != NULL && strcmp(pending, INFO("1920", "50")) == 0);
    free(pending);
    // Another change doesn't wait, and replaces what was held back
    assert(!StarfishVideoInfoChanged(&filter, INFO("1920", "60"), now + SECOND));
    assert(StarfishVideoInfoChanged(&filter, INFO("1280", "60"), now + 2 * SECOND));
    assert(StarfishVideoInfoTakePending(&filter, now += 10 * SECOND) == NULL);
    // After Forget, what was held back goes out at once, and only once
    assert(StarfishVideoInfoChanged(&filter, INFO("1280", "30"), now));
    assert(!StarfishVideoInfoChanged(&filter, INFO("1280", "24"), now + SECOND));
    StarfishVideoInfoForget(&filter);
    pending = StarfishVideoInfoTakePending(&filter, now + SECOND);
    assert(pending != NULL && strcmp(pending, INFO("1280", "24")) == 0);
    free(pending);
    assert(StarfishVideoInfoTakePending(&filter, now += 10 * SECOND) == NULL);
    // Or new info comes first, and replaces it
    assert(StarfishVideoInfoChanged(&filter, INFO("1280", "30"), now));
    assert(!StarfishVideoInfoChanged(&filter, INFO("1280", "24"), now + SECOND));
    StarfishVideoInfoForget(&filter);
    assert(StarfishVideoInfoChanged(&filter, INFO("1280", "50"), now + 2 * SECOND));
    assert(StarfishVideoInfoTakePending(&filter, now += 10 * SECOND) == NULL);
    // Reset drops it
    assert(StarfishVideoInfoChanged(&filter, INFO("1280", "30"), now));
    assert(!StarfishVideoInfoChanged(&filter, INFO("1280", "24"), now + SECOND));
    StarfishVideoInfoReset(&filter);
    assert(StarfishVideoInfoTakePending(&filter, now + 10 * SECOND) == NULL);

    StarfishVideoInfoFilter unused = {0};
    assert(StarfishVideoInfoTakePending(&unused, now) == NULL);
    StarfishVideoInfoReset(&unused);

    // 30 seconds, stopping at different points of the 5 seconds and on either value
    for (int events = 120; events < 144; events++) {
        CheckAlternation(events);
    }
    return 0;
}
