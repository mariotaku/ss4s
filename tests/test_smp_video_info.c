#undef NDEBUG

#include "smp_video_info.h"

#include <assert.h>
#include <stddef.h>

#define SECOND 1000000000ULL
// Each call is 5 seconds after the last, unless a test says otherwise
#define Changed(filter, info) StarfishVideoInfoChanged(filter, info, now += 5 * SECOND)

#define INFO(width, rate) "{\"video\":{\"width\":" width ",\"frameRate\":" rate ",\"codec\":\"H265\"}}"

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
    StarfishVideoInfoForget(&filter);
    return 0;
}
