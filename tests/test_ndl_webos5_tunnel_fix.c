#include <assert.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <NDL_directmedia_v2.h>

#include "ss4s/logging.h"

#define HAVE_DECODER_SYMBOL "gst_rtk_audio_info_set_audio_have_decoder"

static void (*TunnelFixBeforeLoad)(const NDL_DIRECTMEDIA_DATA_INFO_T *info);

static void (*SetHaveDecoder)(void *info, int haveDecoder);

static int NumEarlyTunnelLogs = 0;

static void Log(SS4S_LogLevel level, const char *tag, const char *fmt, ...) {
    (void) level;
    if (strstr(fmt, "set tunnel mode") != NULL) {
        NumEarlyTunnelLogs++;
    }
    va_list args;
    va_start(args, fmt);
    printf("[%s] ", tag);
    vprintf(fmt, args);
    printf("\n");
    va_end(args);
}

static void *Symbol(void *lib, const char *name) {
    void *symbol = dlsym(lib, name);
    assert(symbol != NULL);
    return symbol;
}

/** Load the media, then start the audio decoder the way the GStreamer plugins call into the library */
static void LoadAndStartDecoder(bool hasVideo, NDL_AUDIO_TYPE audioType, int channels) {
    NDL_DIRECTMEDIA_DATA_INFO_T info = {0};
    if (hasVideo) {
        info.video.type = NDL_VIDEO_TYPE_H264;
    }
    if (audioType == NDL_AUDIO_TYPE_OPUS) {
        info.audio.opus.type = audioType;
        info.audio.opus.channels = channels;
    } else {
        info.audio.type = audioType;
    }
    TunnelFixBeforeLoad(&info);
    SetHaveDecoder(NULL, 1);
}

int main(void) {
    void *module = dlopen(TUNNEL_FIX_MODULE, RTLD_NOW);
    assert(module != NULL);
    *(SS4S_LoggingFunction **) Symbol(module, "SS4S_NDL_webOS5_Log") = Log;
    void (*install)(void) = (void (*)(void)) Symbol(module, "SS4S_NDL_webOS5_TunnelFixInstall");
    TunnelFixBeforeLoad = (void (*)(const NDL_DIRECTMEDIA_DATA_INFO_T *)) Symbol(module,
                                                                               "SS4S_NDL_webOS5_TunnelFixBeforeLoad");

    // Without libgstrtkaudio there is nothing to fix: the module stays in its local scope
    install();
    assert(dlsym(RTLD_DEFAULT, HAVE_DECODER_SYMBOL) == NULL);
    assert(NumEarlyTunnelLogs == 0);

    // On a television the library is found by its name. Here it is opened first, so the name resolves to it.
    // Its scope is local too, so the symbol is visible in the global scope only if the module was promoted to it,
    // which is how the GStreamer plugins NDL loads later get bound to it.
    void *rtkAudio = dlopen(GSTRTKAUDIO_MOCK, RTLD_NOW | RTLD_LOCAL);
    assert(rtkAudio != NULL);
    install();
    SetHaveDecoder = (void (*)(void *, int)) Symbol(RTLD_DEFAULT, HAVE_DECODER_SYMBOL);
    assert((void *) SetHaveDecoder == Symbol(module, HAVE_DECODER_SYMBOL));
    assert(NumEarlyTunnelLogs == 0);

    // The load that loses its channels to the race
    LoadAndStartDecoder(true, NDL_AUDIO_TYPE_OPUS, 6);
    assert(NumEarlyTunnelLogs == 1);

    // Loads that don't race, or have nothing to lose, run as the firmware does
    LoadAndStartDecoder(false, NDL_AUDIO_TYPE_OPUS, 6);
    LoadAndStartDecoder(true, NDL_AUDIO_TYPE_OPUS, 2);
    LoadAndStartDecoder(true, NDL_AUDIO_TYPE_PCM, 0);
    LoadAndStartDecoder(true, 0, 0);
    assert(NumEarlyTunnelLogs == 1);

    // Every load is decided on its own
    LoadAndStartDecoder(true, NDL_AUDIO_TYPE_OPUS, 6);
    assert(NumEarlyTunnelLogs == 2);

    // The decoder stopping is not the start of anything
    SetHaveDecoder(NULL, 0);
    assert(NumEarlyTunnelLogs == 2);

    assert(dlclose(rtkAudio) == 0);
    return 0;
}
