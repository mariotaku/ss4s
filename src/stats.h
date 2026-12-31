#pragma once

typedef struct SS4S_StatsItem {
    uint64_t frameTimeUs;
    uint32_t latencyUs;
} SS4S_StatsItem;

typedef struct SS4S_StatsCounter {
    SS4S_StatsItem *items;
    size_t capacity;
    size_t index;
    size_t size;
} SS4S_StatsCounter;

void SS4S_StatsCounterInit(SS4S_StatsCounter *counter, size_t capacity);

void SS4S_StatsCounterDeinit(SS4S_StatsCounter *counter);

/** Forget all recorded frames, keeping the buffer. */
void SS4S_StatsCounterReset(SS4S_StatsCounter *counter);

/**
 * A counter without a buffer records nothing and returns SS4S_VIDEO_STATS_NO_TOKEN: a decoder thread can report a frame
 * while the video is still being opened, or already being closed.
 */
uint32_t SS4S_StatsCounterBeginFrame(SS4S_StatsCounter *counter);

void SS4S_StatsCounterEndFrame(SS4S_StatsCounter *counter, uint32_t beginFrameResult);

/** Ignored by a counter without a buffer. */
void SS4S_StatsCounterReportFrame(SS4S_StatsCounter *counter, uint32_t latencyUs);

int32_t SS4S_StatsCounterGetAverageLatencyUs(const SS4S_StatsCounter *counter, uint32_t intervalUs);
