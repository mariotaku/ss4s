#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum SS4S_AudioCodec {
    SS4S_AUDIO_NONE = 0,
    SS4S_AUDIO_PCM_S16LE = 0x1001,
    SS4S_AUDIO_OPUS = 0x2000,
    SS4S_AUDIO_AAC = 0x4000,
    SS4S_AUDIO_AC3 = 0x8001,
    SS4S_AUDIO_EAC3 = 0x8002,
} SS4S_AudioCodec;

typedef enum SS4S_AudioOpenResult {
    SS4S_AUDIO_OPEN_OK = 0,
    SS4S_AUDIO_OPEN_UNSUPPORTED_CODEC = 1,
    SS4S_AUDIO_OPEN_ERROR = -1,
} SS4S_AudioOpenResult;

typedef enum SS4S_AudioFeedResult {
    SS4S_AUDIO_FEED_OK = 0,
    SS4S_AUDIO_FEED_NOT_READY = 1,
    SS4S_AUDIO_FEED_OVERFLOW = 2,
    SS4S_AUDIO_FEED_ERROR = -1,
} SS4S_AudioFeedResult;

typedef struct SS4S_AudioInfo {
    SS4S_AudioCodec codec;
    int sampleRate;
    int numOfChannels;
    int samplesPerFrame;
    /** For Opus, a standard OpusHead header (RFC 7845, section 5.1), so a 5.1 mapping is listed in the order FL, C, FR,
     * RL, RR, LFE. */
    const unsigned char *codecData;
    size_t codecDataLen;
    const char *appName;
    const char *streamName;
} SS4S_AudioInfo;

/** Layout of multistream Opus packets. The fields are those of the OpusHead header (RFC 7845, section 5.1.1), but the
 * mapping is in ss4s's channel order, as in PCM, not in the header's. */
typedef struct SS4S_OpusLayout {
    uint8_t channels;
    uint8_t streams;
    uint8_t coupled;
    /** Indexed by output channel. For 5.1 the order is FL, FR, C, LFE, RL, RR. */
    uint8_t mapping[8];
} SS4S_OpusLayout;

typedef struct SS4S_AudioCapabilities {
    SS4S_AudioCodec codecs;
    unsigned int maxChannels;
    /** The only surround layout the driver can play Opus in. channels is 0 if the driver has no such limit, or can't
     * play Opus. */
    SS4S_OpusLayout opusSurroundLayout;
} SS4S_AudioCapabilities;

typedef struct SS4S_Player SS4S_Player;

#ifndef SS4S_MODAPI_H

bool SS4S_GetAudioCapabilitiesByCodecs(SS4S_AudioCapabilities *capabilities, SS4S_AudioCodec codecs);

bool SS4S_GetAudioCapabilities(SS4S_AudioCapabilities *capabilities);

SS4S_AudioCodec SS4S_GetAudioPreferredCodecs(const SS4S_AudioInfo *info);

SS4S_AudioOpenResult SS4S_PlayerAudioOpen(SS4S_Player *player, const SS4S_AudioInfo *info);

SS4S_AudioFeedResult SS4S_PlayerAudioFeed(SS4S_Player *player, const unsigned char *data, size_t size);

bool SS4S_PlayerAudioClose(SS4S_Player *player);

#endif // SS4S_MODAPI_H

static inline const char *SS4S_AudioCodecName(SS4S_AudioCodec codec) {
    switch (codec) {
        case SS4S_AUDIO_OPUS:
            return "OPUS";
        case SS4S_AUDIO_AAC:
            return "AAC";
        case SS4S_AUDIO_AC3:
            return "AC3";
        case SS4S_AUDIO_EAC3:
            return "EAC3";
        case SS4S_AUDIO_PCM_S16LE:
            return "PCM-S16LE";
        default:
            return "NONE";
    }
}

#ifdef __cplusplus
}
#endif