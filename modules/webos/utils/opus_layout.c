#include "opus_layout.h"

#include <string.h>

/** An OpusHead header, RFC 7845 section 5.1. Fields that can't be read stay zero. */
static bool ParseOpusHead(const unsigned char *head, size_t len, SS4S_OpusLayout *layout) {
    if (len < 19 || memcmp(head, "OpusHead", 8) != 0 || (head[8] & 0xF0) != 0) {
        return false;
    }
    layout->channels = head[9];
    switch (head[18]) {
        case 0:
            // Mono or stereo in one stream, the header has no layout
            if (layout->channels < 1 || layout->channels > 2) {
                return false;
            }
            layout->streams = 1;
            layout->coupled = layout->channels - 1;
            layout->mapping[1] = layout->coupled;
            return true;
        case 1: {
            if (len < 21) {
                return false;
            }
            layout->streams = head[19];
            layout->coupled = head[20];
            if (layout->channels < 1 || layout->channels > 6 || len < 21u + layout->channels) {
                return false;
            }
            const unsigned char *mapping = head + 21;
            if (layout->channels == 6) {
                // The header lists FL, C, FR, RL, RR, LFE. ss4s's order is FL, FR, C, LFE, RL, RR.
                static const uint8_t header_index[6] = {0, 2, 1, 5, 3, 4};
                for (int i = 0; i < 6; i++) {
                    layout->mapping[i] = mapping[header_index[i]];
                }
            } else {
                memcpy(layout->mapping, mapping, layout->channels);
            }
            return true;
        }
        default:
            return false;
    }
}

static bool IsLayoutSupported(const SS4S_OpusLayout *layout) {
    static const SS4S_OpusLayout mono = {.channels = 1, .streams = 1};
    static const SS4S_OpusLayout stereo = {.channels = 2, .streams = 1, .coupled = 1, .mapping = {0, 1}};
    const SS4S_OpusLayout *wanted = &SS4S_webOS_OpusSurroundLayout;
    if (layout->channels == 1) {
        wanted = &mono;
    } else if (layout->channels == 2) {
        wanted = &stereo;
    }
    return layout->channels == wanted->channels && layout->streams == wanted->streams &&
           layout->coupled == wanted->coupled && memcmp(layout->mapping, wanted->mapping, sizeof(layout->mapping)) == 0;
}

bool SS4S_webOS_CheckOpusHead(const SS4S_AudioInfo *info, SS4S_OpusLayout *layout, SS4S_LoggingFunction *log) {
    memset(layout, 0, sizeof(*layout));
    if (info->codecData == NULL || info->codecDataLen == 0) {
        return true;
    }
    if (ParseOpusHead(info->codecData, info->codecDataLen, layout) && layout->channels == info->numOfChannels &&
        IsLayoutSupported(layout)) {
        return true;
    }
    const uint8_t *got = layout->mapping, *need = SS4S_webOS_OpusSurroundLayout.mapping;
    log(SS4S_LogLevelWarn, "Opus", "Unsupported Opus layout: got a %zu byte header, channels=%u (stream has %d) "
        "streams=%u coupled=%u mapping={%u,%u,%u,%u,%u,%u}, need mono 1/0, stereo 1/1, or 5.1 streams=%u coupled=%u "
        "mapping={%u,%u,%u,%u,%u,%u} (mappings in FL,FR,C,LFE,RL,RR order)", info->codecDataLen, layout->channels,
        info->numOfChannels, layout->streams, layout->coupled, got[0], got[1], got[2], got[3], got[4], got[5],
        SS4S_webOS_OpusSurroundLayout.streams, SS4S_webOS_OpusSurroundLayout.coupled, need[0], need[1], need[2],
        need[3], need[4], need[5]);
    return false;
}
