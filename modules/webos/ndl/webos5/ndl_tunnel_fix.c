/*
 * webOS 5 on Realtek (e.g. LG BX): when one NDL_DirectMediaLoad has both video and multichannel Opus, the
 * non-async rtkalsasink starts at PLAYING while the audio tunnel mode is still 0, because omxaudiodec only sets it
 * after its gap event, which the sink holds until PLAYING (and PLAYING waits for the video preroll). The sink then
 * enables the DSP's "directmedia sink" path, which outputs 2ch PCM until the media is unloaded.
 *
 * libgstrtkalsa and libgstomx import the tunnel mode getter and setter from libgstrtkaudio, so definitions in the
 * global scope take precedence. Until the decoder sets the mode, report the tunnel mode it is about to set; after
 * that, pass the real value through.
 */
#include "ndl_tunnel_fix.h"

#include <dlfcn.h>
#include <stddef.h>

#define TUNNEL_FIX_EXPORTED __attribute__((visibility("default")))

typedef int (TunnelModeGetter)(void *info);

typedef void (TunnelModeSetter)(void *info, int mode);

enum {
    TUNNEL_FIX_OFF = 0,
    TUNNEL_FIX_ARMED,
    TUNNEL_FIX_DECIDED,
};

static int TunnelFixState = TUNNEL_FIX_OFF;

static void *RealSymbol(const char *name);

TUNNEL_FIX_EXPORTED int gst_rtk_audio_info_get_audio_tunnel_mode(void *info);

TUNNEL_FIX_EXPORTED void gst_rtk_audio_info_set_audio_tunnel_mode(void *info, int mode);

bool SS4S_NDL_webOS5_TunnelFixInstall(void) {
    Dl_info dlInfo;
    if (dladdr((void *) gst_rtk_audio_info_get_audio_tunnel_mode, &dlInfo) == 0 || dlInfo.dli_fname == NULL) {
        return false;
    }
    // Promote the already loaded module to the global scope. The handle is kept, so the module stays loaded.
    return dlopen(dlInfo.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_GLOBAL) != NULL;
}

void SS4S_NDL_webOS5_TunnelFixArm(bool enabled) {
    __atomic_store_n(&TunnelFixState, enabled ? TUNNEL_FIX_ARMED : TUNNEL_FIX_OFF, __ATOMIC_SEQ_CST);
}

int gst_rtk_audio_info_get_audio_tunnel_mode(void *info) {
    static TunnelModeGetter *real = NULL;
    TunnelModeGetter *fn = __atomic_load_n(&real, __ATOMIC_ACQUIRE);
    if (fn == NULL) {
        fn = (TunnelModeGetter *) RealSymbol("gst_rtk_audio_info_get_audio_tunnel_mode");
        __atomic_store_n(&real, fn, __ATOMIC_RELEASE);
    }
    int mode = fn != NULL ? fn(info) : 0;
    if (mode == 0 && __atomic_load_n(&TunnelFixState, __ATOMIC_SEQ_CST) == TUNNEL_FIX_ARMED) {
        return 1;
    }
    return mode;
}

void gst_rtk_audio_info_set_audio_tunnel_mode(void *info, int mode) {
    static TunnelModeSetter *real = NULL;
    TunnelModeSetter *fn = __atomic_load_n(&real, __ATOMIC_ACQUIRE);
    if (fn == NULL) {
        fn = (TunnelModeSetter *) RealSymbol("gst_rtk_audio_info_set_audio_tunnel_mode");
        __atomic_store_n(&real, fn, __ATOMIC_RELEASE);
    }
    int armed = TUNNEL_FIX_ARMED;
    __atomic_compare_exchange_n(&TunnelFixState, &armed, TUNNEL_FIX_DECIDED, false, __ATOMIC_SEQ_CST,
                                __ATOMIC_SEQ_CST);
    if (fn != NULL) {
        fn(info, mode);
    }
}

static void *RealSymbol(const char *name) {
    // libgstrtkaudio is only in the GStreamer plugins' local scope, so RTLD_NEXT can't see it.
    void *lib = dlopen("libgstrtkaudio-1.0.so.0", RTLD_NOW | RTLD_NOLOAD);
    if (lib == NULL) {
        return NULL;
    }
    return dlsym(lib, name);
}
