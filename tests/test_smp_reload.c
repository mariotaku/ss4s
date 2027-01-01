// A reload has to leave the SMP player able to play, with its time stamps starting at 0 again. The module sources are
// built against the stand-ins for Starfish below. It is built twice, as some modules use new player objects for each
// load.

#include "smp_player.h"
#include "smp_resource.h"
#include "StarfishMediaAPIs_C.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const SS4S_PlayerDriver StarfishPlayerDriver;
extern const SS4S_VideoDriver StarfishVideoDriver;
extern const SS4S_AudioDriver StarfishAudioDriver;

/** An L for each load and a U for each unload, in order */
static char calls[32];
static int feeds, failures;
static bool feedFails;
static bool loadFails, apiCreateFails, resourceCreateFails;
static int apisCreated, apisAlive, resourcesCreated, resourcesAlive;

#ifdef SS4S_SMP_NEW_PLAYER_PER_LOAD
#define NEW_PLAYER_PER_LOAD true
#else
#define NEW_PLAYER_PER_LOAD false
#endif

struct StarfishMediaAPIs_C {
    int loads;
    bool loaded;
};

struct StarfishResource {
    bool loaded;
};

/** The resource in use, to know whether it was told about the unload before it went away */
static StarfishResource *currentResource;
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
    if (apiCreateFails) {
        return NULL;
    }
    apisCreated++;
    apisAlive++;
    return calloc(1, sizeof(StarfishMediaAPIs_C));
}

bool StarfishMediaAPIs_feed(StarfishMediaAPIs_C *api, const char *payload, char *result, size_t resultLen) {
    CHECK(api->loaded);
    feeds++;
    const char *pts = strstr(payload, "\"pts\":");
    assert(pts != NULL);
    lastPts = strtoull(pts + strlen("\"pts\":"), NULL, 10);
    snprintf(result, resultLen, "%s", feedFails ? "Failed" : "Ok");
    return true;
}

const char *StarfishMediaAPIs_getMediaID(StarfishMediaAPIs_C *api) {
    (void) api;
    return "id";
}

bool StarfishMediaAPIs_load(StarfishMediaAPIs_C *api, const char *payload, StarfishMediaAPIs_callbackWithData *callback,
                            void *data) {
    (void) payload, (void) callback, (void) data;
    Record('L');
    CHECK(!api->loaded);
    CHECK(!NEW_PLAYER_PER_LOAD || api->loads == 0);
    api->loads++;
    api->loaded = !loadFails;
    return !loadFails;
}

bool StarfishMediaAPIs_unload(StarfishMediaAPIs_C *api) {
    CHECK(api->loaded);
    api->loaded = false;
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
    (void) message;
    CHECK(api != NULL);
    return true;
}

void StarfishMediaAPIs_destroy(StarfishMediaAPIs_C *api) {
    CHECK(api != NULL && !api->loaded);
    apisAlive--;
    free(api);
}

StarfishResource *StarfishResourceCreate(const char *appId) {
    (void) appId;
    if (resourceCreateFails) {
        return NULL;
    }
    resourcesCreated++;
    resourcesAlive++;
    currentResource = calloc(1, sizeof(StarfishResource));
    return currentResource;
}

void StarfishResourceDestroy(StarfishResource *res) {
    CHECK(res != NULL && !res->loaded);
    resourcesAlive--;
    free(res);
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
    (void) info;
    CHECK(resource == currentResource);
    resource->loaded = true;
    return true;
}

bool StarfishResourceStartPlaying(StarfishResource *resource) {
    (void) resource;
    return true;
}

bool StarfishResourcePostUnload(StarfishResource *resource) {
    CHECK(resource == currentResource);
    resource->loaded = false;
    return true;
}

static void Log(SS4S_LogLevel level, const char *tag, const char *fmt, ...) {
    (void) level, (void) tag, (void) fmt;
}

static const SS4S_LibraryContext library = {.Log = Log};
const SS4S_LibraryContext *StarfishLibContext = &library;

static const SS4S_VideoInfo videoInfo = {.codec = SS4S_VIDEO_H265, .width = 1920, .height = 1080};
static const SS4S_AudioInfo audioInfo = {.codec = SS4S_AUDIO_PCM_S16LE, .numOfChannels = 2, .sampleRate = 48000};
static const SS4S_VideoHDRInfo hdrInfo = {0};

static SS4S_PlayerContext *CreatePlayer(void) {
    memset(calls, 0, sizeof(calls));
    feeds = 0;
    feedFails = false;
    loadFails = false;
    apiCreateFails = resourceCreateFails = false;
    apisCreated = resourcesCreated = 0;
    SS4S_PlayerContext *player = StarfishPlayerDriver.Create(NULL);
    assert(player != NULL);
    return player;
}

static SS4S_VideoInstance *OpenVideo(SS4S_PlayerContext *player) {
    SS4S_VideoInstance *video = NULL;
    CHECK(StarfishVideoDriver.Open(&videoInfo, NULL, &video, player) == SS4S_VIDEO_OPEN_OK);
    return video;
}

static SS4S_VideoFeedResult Feed(SS4S_VideoInstance *video, SS4S_VideoFeedFlags flags) {
    const unsigned char data[4] = {0};
    return StarfishVideoDriver.Feed(video, data, sizeof(data), SS4S_VIDEO_FEED_DATA_FRAME_START | flags);
}

/** A feed that reaches the media API and succeeds */
static bool Plays(SS4S_VideoInstance *video, SS4S_VideoFeedFlags flags) {
    int before = feeds;
    return Feed(video, flags) == SS4S_VIDEO_FEED_OK && feeds == before + 1;
}

/** The same for a frame that isn't a keyframe */
static bool FeedPlays(SS4S_VideoInstance *video) {
    return Plays(video, SS4S_VIDEO_FEED_DATA_NONE);
}

static bool KeyframePlays(SS4S_VideoInstance *video) {
    return Plays(video, SS4S_VIDEO_FEED_DATA_KEYFRAME);
}

/** After a reload during playback, other frames are held back until a keyframe comes */
static void CheckWaitsForKeyframe(SS4S_VideoInstance *video) {
    int before = feeds;
    for (int i = 0; i < 2; i++) {
        CHECK(Feed(video, SS4S_VIDEO_FEED_DATA_NONE) == SS4S_VIDEO_FEED_REQUEST_KEYFRAME);
    }
    CHECK(feeds == before);
}

static bool SetHDR(SS4S_VideoInstance *video, bool on) {
    return StarfishVideoDriver.SetHDRInfo(video, on ? &hdrInfo : NULL);
}

/** Pretend the player was opened 10 s ago, and check that the fed pts shows it */
static void Age(SS4S_PlayerContext *player, SS4S_VideoInstance *video) {
    player->openTime -= TEN_SECONDS;
    CHECK(FeedPlays(video));
    CHECK(lastPts > TEN_SECONDS);
}

/** The pts has to count from the last load, not from when the player was opened */
static void CheckClockRestarted(SS4S_VideoInstance *video, SS4S_VideoFeedFlags flags) {
    CHECK(Plays(video, flags));
    CHECK(lastPts < TEN_SECONDS);
}

static void Destroy(SS4S_PlayerContext *player, SS4S_VideoInstance *video) {
    StarfishVideoDriver.Close(video);
    StarfishPlayerDriver.Destroy(player);
    CHECK(apisAlive == 0);
    CHECK(resourcesAlive == 0);
}

static void SizeChangedRestartsClock(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    Age(player, video);
    CHECK(StarfishVideoDriver.SizeChanged(video, 1440, 1080));
    CHECK(strcmp(calls, "LUL") == 0);
    CheckClockRestarted(video, SS4S_VIDEO_FEED_DATA_KEYFRAME);
    Destroy(player, video);
}

static void ReopenRestartsClock(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    Age(player, video);
    StarfishVideoDriver.Close(video);
    video = OpenVideo(player);
    CHECK(strcmp(calls, "LUL") == 0);
    CheckClockRestarted(video, SS4S_VIDEO_FEED_DATA_NONE);
    Destroy(player, video);
}

static void SizeChangedWaitsForKeyframe(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    SS4S_AudioInstance *audio = NULL;
    CHECK(StarfishAudioDriver.Open(&audioInfo, &audio, player) == SS4S_AUDIO_OPEN_OK);
    CHECK(FeedPlays(video));
    CHECK(StarfishVideoDriver.SizeChanged(video, 1440, 1080));
    CheckWaitsForKeyframe(video);

    const unsigned char samples[4] = {0};
    int before = feeds;
    CHECK(StarfishAudioDriver.Feed(audio, samples, sizeof(samples)) == SS4S_AUDIO_FEED_OK);
    CHECK(feeds == before + 1);

    // A keyframe that didn't get in doesn't count
    feedFails = true;
    CHECK(Feed(video, SS4S_VIDEO_FEED_DATA_KEYFRAME) == SS4S_VIDEO_FEED_ERROR);
    feedFails = false;
    CheckWaitsForKeyframe(video);
    CHECK(KeyframePlays(video));
    CHECK(FeedPlays(video));

    // A new stream doesn't wait, also if the old one still did
    CHECK(StarfishVideoDriver.SizeChanged(video, 1920, 1080));
    CheckWaitsForKeyframe(video);
    StarfishVideoDriver.Close(video);
    video = OpenVideo(player);
    CHECK(FeedPlays(video));
    StarfishAudioDriver.Close(audio);
    Destroy(player, video);
}

static void HdrOnThenOff(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    CHECK(FeedPlays(video));
    CHECK(SetHDR(video, true));
    Age(player, video);
    CHECK(SetHDR(video, false));
    CHECK(strcmp(calls, "LUL") == 0);
    CheckWaitsForKeyframe(video);
    CheckClockRestarted(video, SS4S_VIDEO_FEED_DATA_KEYFRAME);
    CHECK(FeedPlays(video));
    Destroy(player, video);
}

static void HdrNeverOn(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    CHECK(FeedPlays(video));
    CHECK(SetHDR(video, false));
    CHECK(strcmp(calls, "L") == 0);
    CHECK(FeedPlays(video));
    Destroy(player, video);
}

static void HdrTwiceThenReopen(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    for (int i = 0; i < 2; i++) {
        CHECK(SetHDR(video, true));
        CHECK(FeedPlays(video));
        CHECK(SetHDR(video, false));
        CheckWaitsForKeyframe(video);
        CHECK(KeyframePlays(video));
        CHECK(FeedPlays(video));
    }
    CHECK(strcmp(calls, "LULUL") == 0);
    StarfishVideoDriver.Close(video);
    video = OpenVideo(player);
    CHECK(FeedPlays(video));
    Destroy(player, video);
}

static void HdrWhileWaitingForAudio(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    StarfishPlayerDriver.SetWaitAudioVideoReady(player, true);
    SS4S_VideoInstance *video = OpenVideo(player);
    CHECK(SetHDR(video, true));
    CHECK(SetHDR(video, false));
    CHECK(strcmp(calls, "") == 0);
    SS4S_AudioInstance *audio = NULL;
    CHECK(StarfishAudioDriver.Open(&audioInfo, &audio, player) == SS4S_AUDIO_OPEN_OK);
    CHECK(strcmp(calls, "L") == 0);
    CHECK(FeedPlays(video));
    StarfishAudioDriver.Close(audio);
    Destroy(player, video);
}

static void LoadFailsOnHdrOff(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    CHECK(SetHDR(video, true));
    CHECK(FeedPlays(video));
    loadFails = true;
    CHECK(!SetHDR(video, false));
    CHECK(strcmp(calls, "LUL") == 0);
    int before = feeds;
    CHECK(Feed(video, SS4S_VIDEO_FEED_DATA_NONE) == SS4S_VIDEO_FEED_NOT_READY);
    CHECK(feeds == before);
    Destroy(player, video);
}

/** A layout LG can't play is refused before the player is touched */
static void OpusLayoutChecked(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    // Family 1 stereo header, as 2 streams, 0 coupled, then as 1 stream, 1 coupled
    unsigned char head[23] = {'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1, 2, 0, 0, 0x80, 0xBB, 0, 0, 0, 0, 1, 2, 0, 0, 1};
    const SS4S_AudioInfo opusInfo = {.codec = SS4S_AUDIO_OPUS, .numOfChannels = 2, .sampleRate = 48000,
                                     .codecData = head, .codecDataLen = sizeof(head)};
    SS4S_AudioInstance *audio = NULL;
    CHECK(StarfishAudioDriver.Open(&opusInfo, &audio, player) == SS4S_AUDIO_OPEN_UNSUPPORTED_CODEC);
    CHECK(audio == NULL && !player->hasAudio);
    CHECK(strcmp(calls, "L") == 0);
    CHECK(FeedPlays(video));

    head[19] = 1;
    head[20] = 1;
    CHECK(StarfishAudioDriver.Open(&opusInfo, &audio, player) == SS4S_AUDIO_OPEN_OK);
    CHECK(strcmp(calls, "LUL") == 0);
    StarfishAudioDriver.Close(audio);
    Destroy(player, video);
}

/** The player objects there should have been after this many loads */
static void CheckObjects(int loads) {
    int expected = NEW_PLAYER_PER_LOAD ? loads : 1;
    CHECK(apisCreated == expected);
    CHECK(resourcesCreated == expected);
    CHECK(apisAlive == 1);
    CHECK(resourcesAlive == 1);
}

static void ObjectsPerLoad(void) {
    SS4S_PlayerContext *player = CreatePlayer();
    CheckObjects(1);
    SS4S_VideoInstance *video = OpenVideo(player);
    CheckObjects(1);
    CHECK(StarfishVideoDriver.SizeChanged(video, 1440, 1080));
    CheckObjects(2);
    CHECK(SetHDR(video, true));
    CHECK(SetHDR(video, false));
    CheckObjects(3);
    StarfishVideoDriver.Close(video);
    video = OpenVideo(player);
    CheckObjects(4);
    // A load that failed used its objects too
    loadFails = true;
    CHECK(!StarfishVideoDriver.SizeChanged(video, 1920, 1080));
    loadFails = false;
    CHECK(StarfishVideoDriver.SizeChanged(video, 1920, 1080));
    CheckObjects(6);
    CHECK(KeyframePlays(video));
    Destroy(player, video);
}

static void CreateFails(bool *fails) {
    SS4S_PlayerContext *player = CreatePlayer();
    StarfishPlayerDriver.Destroy(player);
    *fails = true;
    CHECK(StarfishPlayerDriver.Create(NULL) == NULL);
    CHECK(apisAlive == 0);
    CHECK(resourcesAlive == 0);
}

#ifdef SS4S_SMP_NEW_PLAYER_PER_LOAD

/** A reload that can't create the new objects, then the player is closed, or a later load tries again */
static void NewObjectsFail(bool *fails, bool closeWithout) {
    SS4S_PlayerContext *player = CreatePlayer();
    SS4S_VideoInstance *video = OpenVideo(player);
    CHECK(FeedPlays(video));
    *fails = true;
    CHECK(!StarfishVideoDriver.SizeChanged(video, 1440, 1080));
    CHECK(strcmp(calls, "LU") == 0);
    CHECK(apisAlive == 0);
    CHECK(resourcesAlive == 0);
    int before = feeds;
    CHECK(Feed(video, SS4S_VIDEO_FEED_DATA_KEYFRAME) == SS4S_VIDEO_FEED_NOT_READY);
    CHECK(feeds == before);
    CHECK(!SetHDR(video, true));
    CHECK(SetHDR(video, false));
    if (!closeWithout) {
        CHECK(!StarfishVideoDriver.SizeChanged(video, 1440, 1080));
        *fails = false;
        CHECK(StarfishVideoDriver.SizeChanged(video, 1440, 1080));
        CHECK(strcmp(calls, "LUL") == 0);
        CHECK(KeyframePlays(video));
    }
    Destroy(player, video);
}

#endif

int main(void) {
    setenv("APPID", "test", 1);
    HdrOnThenOff();
    HdrNeverOn();
    HdrTwiceThenReopen();
    HdrWhileWaitingForAudio();
    LoadFailsOnHdrOff();
    SizeChangedRestartsClock();
    ReopenRestartsClock();
    SizeChangedWaitsForKeyframe();
    ObjectsPerLoad();
    OpusLayoutChecked();
    CreateFails(&apiCreateFails);
    CreateFails(&resourceCreateFails);
#ifdef SS4S_SMP_NEW_PLAYER_PER_LOAD
    for (int closeWithout = 0; closeWithout < 2; closeWithout++) {
        NewObjectsFail(&apiCreateFails, closeWithout);
        NewObjectsFail(&resourceCreateFails, closeWithout);
    }
#endif
    return failures == 0 ? 0 : 1;
}
