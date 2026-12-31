#pragma once

#include "ss4s/audio.h"

/** The only 5.1 Opus layout LG plays */
static const SS4S_OpusLayout SS4S_webOS_OpusSurroundLayout = {
        .channels = 6,
        .streams = 4,
        .coupled = 2,
        .mapping = {0, 1, 4, 5, 2, 3},
};
