#include <assert.h>
#include <string.h>
#include "ss4s.h"
#include "library.h"

bool SS4S_GetAudioCapabilitiesByCodecs(SS4S_AudioCapabilities *capabilities, SS4S_AudioCodec codecs) {
    const SS4S_AudioDriver *driver = SS4S_GetAudioDriver();
    if (driver == NULL || driver->GetCapabilities == NULL) {
        return false;
    }
    // Drivers only set the fields they know about
    memset(capabilities, 0, sizeof(SS4S_AudioCapabilities));
    return driver->GetCapabilities(capabilities, codecs);
}

bool SS4S_GetAudioCapabilities(SS4S_AudioCapabilities *capabilities) {
    return SS4S_GetAudioCapabilitiesByCodecs(capabilities, SS4S_AUDIO_NONE);
}

SS4S_AudioCodec SS4S_GetAudioPreferredCodecs(const SS4S_AudioInfo *info) {
    const SS4S_AudioDriver *driver = SS4S_GetAudioDriver();
    if (driver == NULL || driver->GetPreferredCodecs == NULL) {
        return SS4S_AUDIO_NONE;
    }
    return driver->GetPreferredCodecs(info);
}

SS4S_AudioOpenResult SS4S_PlayerAudioOpen(SS4S_Player *player, const SS4S_AudioInfo *info) {
    const SS4S_AudioDriver *driver = SS4S_GetAudioDriver();
    if (driver == NULL) {
        return SS4S_AUDIO_OPEN_ERROR;
    }
    bool shared = SS4S_PlayerHasSharedPipeline(player);
    if (shared) {
        /* Lock video_guard before audio_guard to keep a single lock order
         * with video exclusive ops on a shared pipeline. */
        SS4S_FeedGuardPause(&player->video_guard);
    }
    if (!SS4S_FeedGuardBeginOpen(&player->audio_guard)) {
        if (shared) {
            SS4S_FeedGuardResume(&player->video_guard);
        }
        return SS4S_AUDIO_OPEN_ERROR;
    }
    SS4S_AudioInstance *instance = NULL;
    SS4S_AudioOpenResult result = driver->Open(info, &instance, player->context.audio);
    if (result == SS4S_AUDIO_OPEN_OK) {
        assert(instance != NULL);
    }
    SS4S_FeedGuardFinishOpen(&player->audio_guard, result == SS4S_AUDIO_OPEN_OK ? instance : NULL);
    if (shared) {
        SS4S_FeedGuardResume(&player->video_guard);
    }
    return result;
}

SS4S_AudioFeedResult SS4S_PlayerAudioFeed(SS4S_Player *player, const unsigned char *data, size_t size) {
    SS4S_AudioInstance *audio = SS4S_FeedGuardAcquire(&player->audio_guard);
    if (audio == NULL) {
        return SS4S_AUDIO_FEED_NOT_READY;
    }
    const SS4S_AudioDriver *driver = SS4S_GetAudioDriver();
    assert(driver != NULL);
    SS4S_AudioFeedResult result = driver->Feed(audio, data, size);
    SS4S_FeedGuardRelease(&player->audio_guard);
    return result;
}

bool SS4S_PlayerAudioClose(SS4S_Player *player) {
    bool shared = SS4S_PlayerHasSharedPipeline(player);
    if (shared) {
        /* Lock video_guard before audio_guard to keep a single lock order
         * with video exclusive ops on a shared pipeline. */
        SS4S_FeedGuardPause(&player->video_guard);
    }
    SS4S_AudioInstance *audio = SS4S_FeedGuardBeginExclusive(&player->audio_guard);
    if (audio == NULL) {
        if (shared) {
            SS4S_FeedGuardResume(&player->video_guard);
        }
        return false;
    }
    const SS4S_AudioDriver *driver = SS4S_GetAudioDriver();
    assert(driver != NULL);
    driver->Close(audio);
    SS4S_FeedGuardFinishCloseExclusive(&player->audio_guard);
    if (shared) {
        SS4S_FeedGuardResume(&player->video_guard);
    }
    return true;
}
