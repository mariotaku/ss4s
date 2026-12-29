/* Closing or resizing video on ndl-webos4 while the NDL callback thread is inside the video callback.
 *
 * On webOS 4.10, NDL_DirectVideoClose joins the thread that runs the callback. The NDL functions below do the same, and
 * always deliver one more callback after the close has started, so a callback that waits for a lock held by the closing
 * thread hangs every time. The CTest timeout, or the alarm, turns the hang into a failure.
 */

#undef NDEBUG

#include "ndl_common.h"

#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <unistd.h>

// The library looks this up by name, so no header declares it
bool SS4S_ModuleOpen_NDL_WEBOS4(SS4S_Module *module, const SS4S_LibraryContext *context);

#define TOKEN 0x00010002u

static NDLVideoPlayCallback Callback;
static pthread_t DecoderThread;
static atomic_bool DecoderRunning, DecoderStop, DeliverFrame;
static atomic_int FramesBegun, FramesEnded, CallbacksRun, Closes;

static void *DecoderMain(void *arg) {
    (void) arg;
    while (!atomic_load(&DecoderStop)) {
        if (atomic_exchange(&DeliverFrame, false)) {
            Callback(TOKEN);
            atomic_fetch_add(&CallbacksRun, 1);
        }
        usleep(100);
    }
    Callback(TOKEN);
    atomic_fetch_add(&CallbacksRun, 1);
    return NULL;
}

int NDL_DirectVideoOpen(NDL_DIRECTVIDEO_DATA_INFO_T *info) {
    assert(info->width > 0 && info->height > 0);
    assert(!atomic_exchange(&DecoderRunning, true));
    atomic_store(&DecoderStop, false);
    if (Callback != NULL) {
        assert(pthread_create(&DecoderThread, NULL, DecoderMain, NULL) == 0);
    }
    return 0;
}

int NDL_DirectVideoSetCallback(NDLVideoPlayCallback callback) {
    bool start = Callback == NULL;
    Callback = callback;
    if (start) {
        assert(pthread_create(&DecoderThread, NULL, DecoderMain, NULL) == 0);
    }
    return 0;
}

int NDL_DirectVideoPlayWithCallback(const void *data, unsigned int size, unsigned long long userdata) {
    (void) data;
    (void) size;
    assert((uint32_t) userdata == TOKEN);
    atomic_store(&DeliverFrame, true);
    return 0;
}

int NDL_DirectVideoSetArea(int left, int top, int width, int height) {
    (void) left;
    (void) top;
    (void) width;
    (void) height;
    return 0;
}

int NDL_DirectVideoClose(void) {
    assert(atomic_load(&DecoderRunning));
    atomic_store(&DecoderStop, true);
    pthread_join(DecoderThread, NULL);
    atomic_store(&DecoderRunning, false);
    atomic_fetch_add(&Closes, 1);
    return 0;
}

int NDL_DirectAudioOpen(NDL_DIRECTAUDIO_DATA_INFO_T *info) {
    (void) info;
    return 0;
}

int NDL_DirectAudioPlay(void *data, unsigned int size) {
    (void) data;
    (void) size;
    return 0;
}

int NDL_DirectAudioClose(void) {
    return 0;
}

int NDL_DirectMediaInit(const char *appId, ResourceReleased released) {
    (void) appId;
    (void) released;
    return 0;
}

int NDL_DirectMediaQuit(void) {
    return 0;
}

const char *NDL_DirectMediaGetError(void) {
    return "";
}

static void Log(SS4S_LogLevel level, const char *tag, const char *fmt, ...) {
    (void) level;
    (void) tag;
    (void) fmt;
}

static uint32_t BeginFrame(SS4S_Player *player) {
    (void) player;
    atomic_fetch_add(&FramesBegun, 1);
    return TOKEN;
}

static void EndFrame(SS4S_Player *player, uint32_t token) {
    (void) player;
    assert(token == TOKEN);
    atomic_fetch_add(&FramesEnded, 1);
}

static void WaitForCallbacks(int count) {
    while (atomic_load(&CallbacksRun) < count) {
        usleep(100);
    }
}

int main(void) {
    alarm(10);
    SS4S_LibraryContext library = {
            .Log = Log,
            .VideoStats = {.BeginFrame = BeginFrame, .EndFrame = EndFrame},
    };
    SS4S_Module module = {0};
    assert(SS4S_ModuleOpen_NDL_WEBOS4(&module, &library));
    SS4S_PlayerContext *context = module.PlayerDriver->Create(NULL);

    SS4S_VideoInfo info = {.codec = SS4S_VIDEO_H264, .width = 1920, .height = 1080};
    SS4S_VideoExtraInfo extra = {0};
    unsigned char frame[16] = {0};
    for (int i = 0; i < 20; i++) {
        SS4S_VideoInstance *video = NULL;
        atomic_store(&CallbacksRun, 0);
        atomic_store(&FramesEnded, 0);
        assert(module.VideoDriver->Open(&info, &extra, &video, context) == SS4S_VIDEO_OPEN_OK);
        assert(module.VideoDriver->Feed(video, frame, sizeof(frame), 0) == SS4S_VIDEO_FEED_OK);
        WaitForCallbacks(1);
        assert(atomic_load(&FramesEnded) == 1);

        // Another aspect ratio, so this closes the decoder and opens it again
        assert(module.VideoDriver->SizeChanged(video, 1440, 1080));
        assert(atomic_load(&CallbacksRun) == 2);
        assert(module.VideoDriver->Feed(video, frame, sizeof(frame), 0) == SS4S_VIDEO_FEED_OK);
        WaitForCallbacks(3);
        int ended = atomic_load(&FramesEnded);

        // The last callback comes when the player may already be going away, so it must not reach the stats
        module.VideoDriver->Close(video);
        assert(atomic_load(&CallbacksRun) == 4);
        assert(atomic_load(&FramesEnded) == ended);
    }
    assert(atomic_load(&Closes) == 40);
    assert(atomic_load(&FramesBegun) == 40);

    module.PlayerDriver->Destroy(context);
    return 0;
}
