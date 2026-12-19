#pragma once

#include <stdint.h>
#include <time.h>

/**
 * Compute monotonic PTS in milliseconds relative to base using 64-bit arithmetic
 * so 32-bit time_t values above INT32_MAX / 1000 (~24.8 days uptime) never overflow.
 */
static inline uint64_t SS4S_NDL_webOS5_PtsFromTimespecs(struct timespec now, struct timespec base) {
    int64_t nowMs = (int64_t) now.tv_sec * 1000 + (int64_t) (now.tv_nsec / 1000000);
    int64_t baseMs = (int64_t) base.tv_sec * 1000 + (int64_t) (base.tv_nsec / 1000000);
    if (nowMs <= baseMs) {
        return 0;
    }
    return (uint64_t) (nowMs - baseMs);
}
