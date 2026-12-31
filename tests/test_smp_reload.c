// A reload has to leave the SMP player able to play, with its time stamps starting at 0 again. The module sources are
// built against the stand-ins for Starfish below.

#include "smp_player.h"
#include "smp_resource.h"
#include "StarfishMediaAPIs_C.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const SS4S_PlayerDriver StarfishPlayerDriver;
extern const SS4S_VideoDriver StarfishVideoDriver;

/** An L for each load and a U for each unload, in order */
static char calls[32];
static int feeds, failures;
static unsigned long long lastPts;

#define TEN_SECONDS 10000000000ULL

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "%s:%d: check failed: %s (calls: \"%s\")\n", __func__, __LINE__, #cond, calls); \
        failures++; \
    } \
} while (0)

static void Record(char call) {
    size_t len = strlen(calls);
    if (len + 1 < sizeof(calls)) {
        calls[len] = call;
    }
}

StarfishMediaAPIs_C *StarfishMediaAPIs_create(const char *uid) {
    (void) uid;
    return (StarfishMediaAPIs_C *) 1;
}

bool StarfishMediaAPIs_feed(StarfishMediaAPIs_C *api, const char *payload, char *result, size_t resultLen) {
    (void) api;
    feeds++;
    const char *pts = strstr(payload, "\"pts\":");
    assert(pts != NULL);
    lastPts = strtoull(pts + strlen("\"pts\":"), NULL, 10);
    snprintf(result, resultLen, "Ok");
    return true;
}

const char *StarfishMediaAPIs_getMediaID(StarfishMediaAPIs_C *api) {
    (void) api;
    return "id";
}

bool StarfishMediaAPIs_load(StarfishMediaAPIs_C *api, const char *payload, StarfishMediaAPIs_callbackWithData *callback,
                            void *data) {
    (void) api, (void) payload, (void) callback, (void) data;
    Record('L');
    return true;
}

bool StarfishMediaAPIs_unload(StarfishMediaAPIs_C *api) {
    (void) api;
    Record('U');
    return true;
}

bool StarfishMediaAPIs_notifyForeground(StarfishMediaAPIs_C *api) {
    (void) api;
    return true;
}

bool StarfishMediaAPIs_play(StarfishMediaAPIs_C *api) {
    (void) api;
    return true;
}

bool StarfishMediaAPIs_pushEOS(StarfishMediaAPIs_C *api) {
    (void) api;
    return true;
}

bool StarfishMediaAPIs_setHdrInfo(StarfishMediaAPIs_C *api, const char *message) {
    (void) api, (void) message;
    return true;
}

void StarfishMediaAPIs_destroy(StarfishMediaAPIs_C *api) {
    (void) api;
}

StarfishResource *StarfishResourceCreate(const char *appId) {
    (void) appId;
    return (StarfishResource *) 1;
}

void StarfishResourceDestroy(StarfishResource *res) {
    (void) res;
}

bool StarfishResourcePopulateLoadPayload(StarfishResource *resource, jvalue_ref arg,
                                         const SS4S_AudioInfo *audioInfo, const SS4S_VideoInfo *videoInfo) {
    (void) resource, (void) arg, (void) audioInfo, (void) videoInfo;
    return true;
}

bool StarfishResourceSetMediaId(StarfishResource *resource, const char *connId) {
    (void) resource, (void) connId;
    return true;
}

bool StarfishResourceSetMediaAudioData(StarfishResource *resource, const char *data) {
    (void) resource, (void) data;
    return true;
}

bool StarfishResourceSetMediaVideoData(StarfishResource *resource, const char *data, bool hdr) {
    (void) resource, (void) data, (void) hdr;
    return true;
}

bool StarfishResourceLoadCompleted(StarfishResource *resource, const char *mediaId) {
    (void) resource, (void) mediaId;
    return true;
}

bool StarfishResourcePostLoad(StarfishResource *resource, const SS4S_VideoInfo *info) {
    (void) resource, (void) info;
    return true;
}

bool StarfishResourceStartPlaying(StarfishResource *resource) {
    (void) resource;
    return true;
}

bool StarfishResourcePostUnload(StarfishResource *resource) {
    (void) resource;
    return true;
}

static void Log(SS4S_LogLevel level, const char *tag, const char *fmt, ...) {
    (void) level, (void) tag, (void) fmt;
}

static const SS4S_LibraryContext library = {.Log = Log};
const SS4S_LibraryContext *StarfishLibContext = &library;

static const SS4S_VideoInfo videoInfo = {.codec = SS4S_VIDEO_H265, .width = 1920, .height = 1080};

static SS4S_PlayerContext *CreatePlayer(void) {
    memset(calls, 0, sizeof(calls));
    feeds = 0;
    SS4S_PlayerContext *player = StarfishPlayerDriver.Create(NULL);
    assert(player != NULL);
    return player;
}

static SS4S_VideoInstance *OpenVideo(SS4S_PlayerContext *player) {
    SS4S_VideoInstance *video = NULL;
    CHECK(StarfishVideoDriver.Open(&videoInfo, NULL, &video, player) == SS4S_VIDEO_OPEN_OK);
    return video;
}

static SS4S_VideoFeedResult Feed(SS4S_VideoInstance *video) {
    const unsigned char data[4] = {0};
    return StarfishVideoDriver.Feed(video, data, sizeof(data), SS4S_VIDEO_FEED_DATA_FRAME_START);
}

/** A feed that reaches the media API and succeeds */
static bool FeedPlays(SS4S_VideoInstance *video) {
    int before = feeds;
    return Feed(video) == SS4S_VIDEO_FEED_OK && feeds == before + 1;
}

/** Pretend the player was opened 10 s ago, and check that the fed pts shows it */
static void Age(SS4S_PlayerContext *player, SS4S_VideoInstance *video) {
    player->openTime -= TEN_SECONDS;
    CHECK(FeedPlays(video));
    CHECK(lastPts > TEN_SECONDS);
}

/** The pts has to count from the last load, not from when the player was opened */
static void CheckClockRestarted(SS4S_VideoInstance *video) {
    CHECK(FeedPlays(video));
    CHECK(lastPts < TEN_SECONDS);
}

static void Destroy(SS4S_PlayerContext *player, SS4S_VideoInstance *video) {
    StarfishVideoDriver.Close(video);
    StarfishPlayerDriver.Destroy(player);
}

static void SizeChangedRestartsClock(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    Age(player, video);
    CHECK(StarfishVideoDriver.SizeChanged(video, 1440, 1080));
    CHECK(strcmp(calls, "LUL") == 0);
    CheckClockRestarted(video);
    Destroy(player, video);
}

static void ReopenRestartsClock(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    Age(player, video);
    StarfishVideoDriver.Close(video);
    video = OpenVideo(player);
    CHECK(strcmp(calls, "LUL") == 0);
    CheckClockRestarted(video);
    Destroy(player, video);
}

int main(void) {
    setenv("APPID", "test", 1);
    SizeChangedRestartsClock();
    ReopenRestartsClock();
    return failures == 0 ? 0 : 1;
}
