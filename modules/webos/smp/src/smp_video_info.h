#pragma once

#include <stdbool.h>
#include <stdint.h>

/** The last video info passed on to the TV. Zero-initialize before use. */
typedef struct StarfishVideoInfoFilter {
    /** The video info with the frame rate value cut out, or NULL to pass on the next one in any case */
    char *sent;
    double frameRate;
    /** When it was last passed on only for its frame rate, in nanoseconds. 0 if something else changed since. */
    uint64_t rateTime;
    /** The latest video info held back by the 5 second limit, complete with its frame rate, or NULL */
    char *pending;
} StarfishVideoInfoFilter;

/**
 * Check if video info has to be passed on, and remember it if so. The frame rate in it is measured, so it moves a
 * little all the time (119.98, 119.99...), and at 120 FPS it can also jump between 60 and 121. If nothing else changed,
 * moves of up to 5% are ignored. The first larger one is passed on, and after that at most one every 5 seconds. One held
 * back by that limit is kept for StarfishVideoInfoTakePending, because no other info may come after it.
 * @param info JSON from STARFISH_EVENT_STR_VIDEO_INFO
 * @param now Current time in nanoseconds, from a clock that never goes back
 */
bool StarfishVideoInfoChanged(StarfishVideoInfoFilter *filter, const char *info, uint64_t now);

/**
 * Get the video info that was held back, once the 5 seconds are over or after StarfishVideoInfoForget, and remember it
 * as passed on.
 * @param now Current time, as for StarfishVideoInfoChanged
 * @return The video info, to be freed by the caller, or NULL if there is nothing to pass on
 */
char *StarfishVideoInfoTakePending(StarfishVideoInfoFilter *filter, uint64_t now);

/**
 * Pass on the next video info in any case. What was held back is kept, and no longer waits, because no other info may
 * come after it.
 */
void StarfishVideoInfoForget(StarfishVideoInfoFilter *filter);

/** Forget, and also drop what was held back, for a new stream or before the filter goes away. Frees what it holds. */
void StarfishVideoInfoReset(StarfishVideoInfoFilter *filter);
