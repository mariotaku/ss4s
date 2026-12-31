#include "smp_video_info.h"

#include <stdlib.h>
#include <string.h>

#define FRAME_RATE_KEY "\"frameRate\""
#define FRAME_RATE_INTERVAL_NS 5000000000ULL

/** Cut the frame rate value out of the JSON and return it. Returns 0 if there is none. */
static double TakeFrameRate(char *info) {
    char *key = strstr(info, FRAME_RATE_KEY);
    char *colon = key != NULL ? strchr(key + strlen(FRAME_RATE_KEY), ':') : NULL;
    if (colon == NULL) {
        return 0;
    }
    char *value = colon + 1, *end = value;
    double frameRate = strtod(value, &end);
    memmove(value, end, strlen(end) + 1);
    return frameRate;
}

static void DropPending(StarfishVideoInfoFilter *filter) {
    free(filter->pending);
    filter->pending = NULL;
}

bool StarfishVideoInfoChanged(StarfishVideoInfoFilter *filter, const char *info, uint64_t now) {
    if (info == NULL) {
        return false;
    }
    char *rest = strdup(info);
    if (rest == NULL) {
        DropPending(filter);
        return true;
    }
    double frameRate = TakeFrameRate(rest);
    double difference = frameRate - filter->frameRate;
    if (difference < 0) {
        difference = -difference;
    }
    bool onlyRate = filter->sent != NULL && strcmp(filter->sent, rest) == 0;
    if (onlyRate && difference <= filter->frameRate * 0.05) {
        // The rate came back, so what was held back is out of date
        DropPending(filter);
        free(rest);
        return false;
    }
    if (onlyRate && filter->rateTime != 0 && now - filter->rateTime < FRAME_RATE_INTERVAL_NS) {
        DropPending(filter);
        filter->pending = strdup(info);
        free(rest);
        return false;
    }
    DropPending(filter);
    free(filter->sent);
    filter->sent = rest;
    filter->frameRate = frameRate;
    filter->rateTime = onlyRate ? now : 0;
    return true;
}

char *StarfishVideoInfoTakePending(StarfishVideoInfoFilter *filter, uint64_t now) {
    if (filter->pending == NULL || (filter->rateTime != 0 && now - filter->rateTime < FRAME_RATE_INTERVAL_NS)) {
        return NULL;
    }
    char *info = filter->pending;
    filter->pending = NULL;
    if (!StarfishVideoInfoChanged(filter, info, now)) {
        free(info);
        return NULL;
    }
    return info;
}

void StarfishVideoInfoForget(StarfishVideoInfoFilter *filter) {
    free(filter->sent);
    filter->sent = NULL;
    filter->frameRate = 0;
    filter->rateTime = 0;
}

void StarfishVideoInfoReset(StarfishVideoInfoFilter *filter) {
    DropPending(filter);
    StarfishVideoInfoForget(filter);
}
