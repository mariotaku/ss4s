/*
 * The steps of omxaudiodec and rtkalsasink that touch the shared GstRtkAudioInfo, for a test to call in the order
 * a pipeline would run them.
 */
typedef struct GstRtkAudioInfo GstRtkAudioInfo;

int gst_rtk_audio_info_ensure(void *element, GstRtkAudioInfo **info);

int gst_rtk_audio_info_get_audio_tunnel_mode(GstRtkAudioInfo *info);

void gst_rtk_audio_info_set_audio_tunnel_mode(GstRtkAudioInfo *info, int tunnel_mode);

int gst_rtk_audio_info_get_audio_have_decoder(GstRtkAudioInfo *info);

void gst_rtk_audio_info_set_audio_have_decoder(GstRtkAudioInfo *info, int have_decoder);

static GstRtkAudioInfo *audio_info(void) {
    GstRtkAudioInfo *info = 0;
    gst_rtk_audio_info_ensure(0, &info);
    return info;
}

/** READY to PAUSED: the decoder registers itself */
void mock_omxaudiodec_start(void) {
    gst_rtk_audio_info_set_audio_have_decoder(audio_info(), 1);
}

/** First caps: the decoder reports the tunnel mode. On webOS 5 that is after its gap event came back from the sink. */
void mock_omxaudiodec_set_format(int tunnel_mode) {
    gst_rtk_audio_info_set_audio_tunnel_mode(audio_info(), tunnel_mode);
}

void mock_omxaudiodec_stop(void) {
    gst_rtk_audio_info_set_audio_have_decoder(audio_info(), 0);
    gst_rtk_audio_info_set_audio_tunnel_mode(audio_info(), 0);
}

/**
 * PAUSED to PLAYING.
 * @return The tunnel mode the sink starts in. With 0 the real sink writes "fw@ gstdirectmediasink" to the DSP.
 */
int mock_rtkalsasink_start(void) {
    GstRtkAudioInfo *info = audio_info();
    int tunnel_mode = gst_rtk_audio_info_get_audio_tunnel_mode(info);
    if (tunnel_mode && !gst_rtk_audio_info_get_audio_have_decoder(info)) {
        gst_rtk_audio_info_set_audio_tunnel_mode(info, 0);
        tunnel_mode = 0;
    }
    return tunnel_mode;
}
