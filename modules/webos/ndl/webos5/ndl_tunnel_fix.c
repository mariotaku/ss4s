/*
 * webOS 5 on Realtek (K6HP/K6LP, e.g. LG BX) plays multichannel Opus as 2ch PCM when the same NDL_DirectMediaLoad
 * also has video.
 *
 * The audio decoder (omxaudiodec) and the audio sink (rtkalsasink) share a GstRtkAudioInfo. Opus keeps its channels
 * only in tunnel mode, which the decoder reports there. On this firmware the decoder sends a gap event to the sink
 * first, and the sink holds that event, and with it the decoder, until the pipeline is PLAYING. With video, PLAYING
 * waits for the first picture, so the sink starts while the tunnel mode is still 0. It then switches the DSP to its
 * "directmedia sink" path, which stays 2ch PCM until the media is unloaded. Later firmwares report the tunnel mode
 * before anything can block the decoder, so there the early set below changes nothing.
 *
 * The decoder registers itself in that shared info when it starts, before the gap event. Both GStreamer plugins
 * import the GstRtkAudioInfo accessors from libgstrtkaudio, so a definition in the global scope takes precedence.
 * The one below sees the decoder register, and sets the tunnel mode right there instead of after the gap event. The
 * decoder still sets its own value later.
 */
#include "ndl_tunnel_fix.h"
#include "ndl_logging.h"

#include <dlfcn.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#define TUNNEL_FIX_EXPORTED __attribute__((visibility("default")))

/** What the decoder reports for Opus: decoded in the DSP, which also feeds the output ("half-tunnel") */
#define TUNNEL_MODE_OPUS 1

typedef void (AudioInfoSetter)(void *info, int value);

static atomic_bool EarlyTunnelMode = false;

TUNNEL_FIX_EXPORTED void gst_rtk_audio_info_set_audio_have_decoder(void *info, int haveDecoder);

/**
 * The library is usually not loaded yet when the module opens. Only a Realtek set has it. It is not closed again:
 * the GStreamer plugins load it anyway, and unloading it could leave GLib state behind.
 */
static bool HasRealtekAudioLibrary(void) {
    void *lib = dlopen("libgstrtkaudio-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (lib == NULL) {
        return false;
    }
    return dlsym(lib, "gst_rtk_audio_info_set_audio_have_decoder") != NULL &&
           dlsym(lib, "gst_rtk_audio_info_set_audio_tunnel_mode") != NULL;
}

void SS4S_NDL_webOS5_TunnelFixInstall(void) {
    if (!HasRealtekAudioLibrary()) {
        return;
    }
    // ss4s opens modules in a local scope. Promote this one to the global scope, which the plugins NDL loads later
    // are bound against. The handle is kept, so the module stays loaded.
    Dl_info self;
    if (dladdr((void *) gst_rtk_audio_info_set_audio_have_decoder, &self) == 0 ||
        dlopen(self.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_GLOBAL) == NULL) {
        SS4S_NDL_webOS5_Log(SS4S_LogLevelWarn, "NDL", "Can't install the tunnel mode fix, multichannel Opus with "
                                                      "video will be played as 2ch");
        return;
    }
    SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "Installed the audio tunnel mode fix");
}

void SS4S_NDL_webOS5_TunnelFixBeforeLoad(const NDL_DIRECTMEDIA_DATA_INFO_T *info) {
    // Without video nothing holds the sink back, and 2ch has no channels to lose. Leave those loads as they are.
    atomic_store(&EarlyTunnelMode, info->video.type != 0 && info->audio.type == NDL_AUDIO_TYPE_OPUS &&
                                   info->audio.opus.channels > 2);
}

void gst_rtk_audio_info_set_audio_have_decoder(void *info, int haveDecoder) {
    // libgstrtkaudio is only in the scope of the plugins that need it, so RTLD_NEXT can't find the real functions
    void *lib = dlopen("libgstrtkaudio-1.0.so.0", RTLD_NOW | RTLD_NOLOAD);
    if (lib == NULL) {
        return;
    }
    AudioInfoSetter *setHaveDecoder = (AudioInfoSetter *) dlsym(lib, "gst_rtk_audio_info_set_audio_have_decoder");
    AudioInfoSetter *setTunnelMode = (AudioInfoSetter *) dlsym(lib, "gst_rtk_audio_info_set_audio_tunnel_mode");
    if (setHaveDecoder != NULL) {
        setHaveDecoder(info, haveDecoder);
    }
    if (haveDecoder && setTunnelMode != NULL && atomic_load(&EarlyTunnelMode)) {
        setTunnelMode(info, TUNNEL_MODE_OPUS);
        SS4S_NDL_webOS5_Log(SS4S_LogLevelInfo, "NDL", "Audio decoder started, set tunnel mode %d ahead of it",
                            TUNNEL_MODE_OPUS);
    }
    dlclose(lib);
}
