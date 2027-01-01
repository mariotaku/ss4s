#pragma once

#include <stdbool.h>

#include "ss4s/audio.h"
#include "ss4s/logging.h"

/** The only 5.1 Opus layout LG plays, in ss4s's channel order */
static const SS4S_OpusLayout SS4S_webOS_OpusSurroundLayout = {
        .channels = 6,
        .streams = 4,
        .coupled = 2,
        .mapping = {0, 1, 4, 5, 2, 3},
};

/**
 * Read the OpusHead header in info->codecData, and check that LG can play its layout: mono, stereo, or the 5.1 layout
 * above. A stream without a header is accepted, as the app vouches for its layout.
 * @param layout The layout in the header, with the mapping in ss4s's channel order. All zero if there's no header.
 * @param log Used to warn about a header that's rejected
 */
bool SS4S_webOS_CheckOpusHead(const SS4S_AudioInfo *info, SS4S_OpusLayout *layout, SS4S_LoggingFunction *log);
