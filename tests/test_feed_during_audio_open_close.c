/*
 * Video must be refused while audio is being opened or closed only if the two share a pipeline. Where they are decoded
 * independently, refusing it just drops frames.
 */

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdbool.h>
#include <string.h>

#include "ss4s.h"
#include "test_driver_module.h"

static pthread_mutex_t Mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t Cond = PTHREAD_COND_INITIALIZER;
static bool Entered, Released;

/* Holds the driver call open until the test releases it */
static void Block(const SS4S_LibraryContext *lib, SS4S_Player *player) {
    (void) lib;
    (void) player;
    pthread_mutex_lock(&Mutex);
    Entered = true;
    pthread_cond_broadcast(&Cond);
    while (!Released) {
        pthread_cond_wait(&Cond, &Mutex);
    }
    pthread_mutex_unlock(&Mutex);
}

static void *OpenAudio(void *player) {
    SS4S_AudioInfo info = {.codec = SS4S_AUDIO_PCM_S16LE, .numOfChannels = 2, .sampleRate = 48000,
                           .samplesPerFrame = 240};
    SS4S_AudioOpenResult result = SS4S_PlayerAudioOpen(player, &info);
    assert(result == SS4S_AUDIO_OPEN_OK);
    return NULL;
}

static void *CloseAudio(void *player) {
    bool closed = SS4S_PlayerAudioClose(player);
    assert(closed);
    return NULL;
}

static SS4S_VideoFeedResult FeedVideo(SS4S_Player *player) {
    unsigned char data[16] = {0};
    return SS4S_PlayerVideoFeed(player, data, sizeof(data), 0);
}

static void FeedVideoDuring(void *(*call)(void *), SS4S_Player *player, SS4S_VideoFeedResult expected) {
    Entered = Released = false;
    pthread_t thread;
    int rc = pthread_create(&thread, NULL, call, player);
    assert(rc == 0);

    pthread_mutex_lock(&Mutex);
    while (!Entered) {
        pthread_cond_wait(&Cond, &Mutex);
    }
    pthread_mutex_unlock(&Mutex);

    SS4S_VideoFeedResult result = FeedVideo(player);
    assert(result == expected);

    pthread_mutex_lock(&Mutex);
    Released = true;
    pthread_cond_broadcast(&Cond);
    pthread_mutex_unlock(&Mutex);
    pthread_join(thread, NULL);

    result = FeedVideo(player);
    assert(result == SS4S_VIDEO_FEED_OK);
}

int main(int argc, char *argv[]) {
    assert(argc > 1);
    bool shared = strcmp(argv[1], "shared") == 0;
    assert(shared || strcmp(argv[1], "independent") == 0);

    void *module = dlopen(TEST_DRIVER_MODULE, RTLD_NOW);
    assert(module != NULL);
    SS4S_TestDriverHooks *hooks = dlsym(module, "SS4S_TestDriver");
    assert(hooks != NULL);
    hooks->sharedPipeline = shared;
    hooks->audioOpen = Block;
    hooks->audioClose = Block;

    SS4S_Config config = {.audioDriver = "test-driver", .videoDriver = "test-driver"};
    SS4S_Init(argc, argv, &config);
    SS4S_PostInit(argc, argv);
    SS4S_Player *player = SS4S_PlayerOpen();
    assert(player != NULL);

    SS4S_VideoInfo info = {.codec = SS4S_VIDEO_H264, .width = 1920, .height = 1080};
    SS4S_VideoOpenResult openResult = SS4S_PlayerVideoOpen(player, &info);
    assert(openResult == SS4S_VIDEO_OPEN_OK);

    SS4S_VideoFeedResult expected = shared ? SS4S_VIDEO_FEED_NOT_READY : SS4S_VIDEO_FEED_OK;
    FeedVideoDuring(OpenAudio, player, expected);
    FeedVideoDuring(CloseAudio, player, expected);

    SS4S_PlayerVideoClose(player);
    SS4S_PlayerClose(player);
    SS4S_Quit();
    dlclose(module);
    return 0;
}
