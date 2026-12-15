#pragma once

#include <stdbool.h>

#ifdef _MSC_VER
// MSVC can build C11 code without support for <stdatomic.h>.
#include <intrin.h>

typedef long SS4S_VideoStatsFlag;

static inline void VideoStatsFlagInit(SS4S_VideoStatsFlag *flag) {
    *flag = 1;
}

static inline bool VideoStatsFlagLoad(SS4S_VideoStatsFlag *flag) {
    return _InterlockedCompareExchange(flag, 0, 0) != 0;
}

static inline void VideoStatsFlagStore(SS4S_VideoStatsFlag *flag, bool enabled) {
    _InterlockedExchange(flag, enabled);
}
#else
#include <stdatomic.h>

typedef atomic_bool SS4S_VideoStatsFlag;

static inline void VideoStatsFlagInit(SS4S_VideoStatsFlag *flag) {
    atomic_init(flag, true);
}

// The flag publishes no other data. The player mutex protects the counters.
static inline bool VideoStatsFlagLoad(SS4S_VideoStatsFlag *flag) {
    return atomic_load_explicit(flag, memory_order_relaxed);
}

static inline void VideoStatsFlagStore(SS4S_VideoStatsFlag *flag, bool enabled) {
    atomic_store_explicit(flag, enabled, memory_order_relaxed);
}
#endif
