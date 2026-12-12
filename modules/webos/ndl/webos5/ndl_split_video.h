#pragma once

#include "ndl_common.h"

/*
 * On webOS 5, an NDL load that carries both video and multichannel Opus downmixes the audio to stereo, while an
 * audio-only NDL load keeps all channels. In that case video goes to its own Starfish player instead, loaded the
 * same way NDL loads video internally (DIRECTMEDIA-ES-PLAYER), and NDL keeps the audio.
 */

#if SS4S_NDL_SPLIT_VIDEO

bool SS4S_NDL_webOS5_SplitVideoWanted(const SS4S_PlayerContext *context);

/* Called with SS4S_NDL_webOS5_Lock held */
bool SS4S_NDL_webOS5_SplitVideoLoad(SS4S_PlayerContext *context);

/* Called with SS4S_NDL_webOS5_Lock held */
void SS4S_NDL_webOS5_SplitVideoUnload(SS4S_PlayerContext *context);

/* Called with SS4S_NDL_webOS5_Lock held */
bool SS4S_NDL_webOS5_SplitVideoLoaded(const SS4S_PlayerContext *context);

/* Called with SS4S_NDL_webOS5_Lock held */
SS4S_VideoFeedResult SS4S_NDL_webOS5_SplitVideoFeed(SS4S_PlayerContext *context, const unsigned char *data,
                                                    size_t size);

/* Called with SS4S_NDL_webOS5_Lock held. Applies context->hdrInfo */
bool SS4S_NDL_webOS5_SplitVideoSetHDRInfo(SS4S_PlayerContext *context);

void SS4S_NDL_webOS5_SplitVideoDestroy(SS4S_PlayerContext *context);

#else

static inline bool SS4S_NDL_webOS5_SplitVideoWanted(const SS4S_PlayerContext *context) {
    (void) context;
    return false;
}

static inline bool SS4S_NDL_webOS5_SplitVideoLoad(SS4S_PlayerContext *context) {
    (void) context;
    return false;
}

static inline void SS4S_NDL_webOS5_SplitVideoUnload(SS4S_PlayerContext *context) {
    (void) context;
}

static inline bool SS4S_NDL_webOS5_SplitVideoLoaded(const SS4S_PlayerContext *context) {
    (void) context;
    return false;
}

static inline SS4S_VideoFeedResult SS4S_NDL_webOS5_SplitVideoFeed(SS4S_PlayerContext *context,
                                                                  const unsigned char *data, size_t size) {
    (void) context;
    (void) data;
    (void) size;
    return SS4S_VIDEO_FEED_ERROR;
}

static inline bool SS4S_NDL_webOS5_SplitVideoSetHDRInfo(SS4S_PlayerContext *context) {
    (void) context;
    return false;
}

static inline void SS4S_NDL_webOS5_SplitVideoDestroy(SS4S_PlayerContext *context) {
    (void) context;
}

#endif
