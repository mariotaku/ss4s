#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "ss4s/video.h"

/** Holds a copy of the frame with the end-of-sequence NAL. Zero-initialize before use, and use from one thread at a time. */
typedef struct SS4S_webOS_EndOfSequence {
    bool enabled;
    unsigned char *buffer;
    size_t capacity;
} SS4S_webOS_EndOfSequence;

/**
 * Decide if frames of the stream about to start get an end-of-sequence NAL. The K5LP decoder doesn't start a picture until
 * data of the next one arrives, which costs a whole frame of latency. An end-of-sequence NAL makes it start at once.
 *
 * The standards want an IDR (H.264) or IRAP (H.265) picture after that NAL. The K5LP decoder doesn't mind that there is
 * none, but others may, so by default this is only enabled on K5LP. The environment variable SS4S_WEBOS_END_OF_SEQUENCE
 * set to 0 or 1 disables or enables it on any TV.
 */
void SS4S_webOS_EndOfSequenceInit(SS4S_webOS_EndOfSequence *eos);

/**
 * Append the NAL to a complete frame, if enabled.
 * @param size Size of the frame, updated if the NAL was added
 * @return The frame to feed, valid until the next call. The input itself if nothing was added.
 */
const unsigned char *SS4S_webOS_EndOfSequenceAppend(SS4S_webOS_EndOfSequence *eos, SS4S_VideoCodec codec,
                                                    const unsigned char *data, size_t *size);

void SS4S_webOS_EndOfSequenceFree(SS4S_webOS_EndOfSequence *eos);
