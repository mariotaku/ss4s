#include <assert.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <NDL_directmedia_v2.h>

#include "ss4s/logging.h"

static void (*TunnelFixInstall)(void);

static void (*TunnelFixBeforeLoad)(const NDL_DIRECTMEDIA_DATA_INFO_T *info);

static void (*DecoderStart)(void);

static void (*DecoderSetFormat)(int tunnelMode);

static void (*DecoderStop)(void);

static int (*SinkStart)(void);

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

/** NDL loads the plugins when it builds its first pipeline, which is after the module was opened. */
static void *LoadPlugins(void) {
    void *plugins = dlopen(GSTRTK_PLUGINS_MOCK, RTLD_NOW);
    assert(plugins != NULL);
    DecoderStart = (void (*)(void)) Symbol(plugins, "mock_omxaudiodec_start");
    DecoderSetFormat = (void (*)(int)) Symbol(plugins, "mock_omxaudiodec_set_format");
    DecoderStop = (void (*)(void)) Symbol(plugins, "mock_omxaudiodec_stop");
    SinkStart = (int (*)(void)) Symbol(plugins, "mock_rtkalsasink_start");
    return plugins;
}

/**
 * Load the media, and run the pipeline in the order webOS 5 does when there is video: the sink starts before the
 * decoder gets to report the tunnel mode.
 * @return The tunnel mode the sink started in
 */
static int LoadAndPlay(bool hasVideo, NDL_AUDIO_TYPE audioType, int channels) {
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

    DecoderStart();
    int tunnelMode = SinkStart();
    DecoderSetFormat(1);
    assert(SinkStart() == 1);
    DecoderStop();
    assert(SinkStart() == 0);
    return tunnelMode;
}

int main(void) {
    void *module = dlopen(TUNNEL_FIX_MODULE, RTLD_NOW);
    assert(module != NULL);
    *(SS4S_LoggingFunction **) Symbol(module, "SS4S_NDL_webOS5_Log") = Log;
    TunnelFixInstall = (void (*)(void)) Symbol(module, "SS4S_NDL_webOS5_TunnelFixInstall");
    TunnelFixBeforeLoad = (void (*)(const NDL_DIRECTMEDIA_DATA_INFO_T *)) Symbol(module,
                                                                               "SS4S_NDL_webOS5_TunnelFixBeforeLoad");

    // Without libgstrtkaudio there is nothing to fix, whatever is played
    TunnelFixInstall();
    void *plugins = LoadPlugins();
    assert(LoadAndPlay(true, NDL_AUDIO_TYPE_OPUS, 6) == 0);
    assert(NumEarlyTunnelLogs == 0);
    assert(dlclose(plugins) == 0);

    // On a television the library is found by its name. Here it is opened first, so the name resolves to it.
    void *rtkAudio = dlopen(GSTRTKAUDIO_MOCK, RTLD_NOW | RTLD_LOCAL);
    assert(rtkAudio != NULL);
    TunnelFixInstall();
    assert(dlclose(rtkAudio) == 0);
    plugins = LoadPlugins();

    // The load that loses its channels to the race
    assert(LoadAndPlay(true, NDL_AUDIO_TYPE_OPUS, 6) == 1);
    assert(NumEarlyTunnelLogs == 1);

    // Loads that don't race, or have nothing to lose, run as the firmware does
    assert(LoadAndPlay(false, NDL_AUDIO_TYPE_OPUS, 6) == 0);
    assert(LoadAndPlay(true, NDL_AUDIO_TYPE_OPUS, 2) == 0);
    assert(LoadAndPlay(true, NDL_AUDIO_TYPE_PCM, 0) == 0);
    assert(LoadAndPlay(true, 0, 0) == 0);
    assert(NumEarlyTunnelLogs == 1);

    // Every load is decided on its own
    assert(LoadAndPlay(true, NDL_AUDIO_TYPE_OPUS, 6) == 1);
    assert(NumEarlyTunnelLogs == 2);

    assert(dlclose(plugins) == 0);
    return 0;
}
