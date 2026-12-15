typedef struct GstRtkAudioInfo {
    int tunnel_mode;
    int have_decoder;
} GstRtkAudioInfo;

/* One pipeline at a time, so there is one info for the elements to share */
static GstRtkAudioInfo pipeline_info;

int gst_rtk_audio_info_ensure(void *element, GstRtkAudioInfo **info) {
    (void) element;
    *info = &pipeline_info;
    return 1;
}

int gst_rtk_audio_info_get_audio_tunnel_mode(GstRtkAudioInfo *info) {
    return info->tunnel_mode;
}

void gst_rtk_audio_info_set_audio_tunnel_mode(GstRtkAudioInfo *info, int tunnel_mode) {
    info->tunnel_mode = tunnel_mode;
}

int gst_rtk_audio_info_get_audio_have_decoder(GstRtkAudioInfo *info) {
    return info->have_decoder;
}

void gst_rtk_audio_info_set_audio_have_decoder(GstRtkAudioInfo *info, int have_decoder) {
    info->have_decoder = have_decoder;
}
