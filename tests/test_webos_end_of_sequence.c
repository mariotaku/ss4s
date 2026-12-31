#undef NDEBUG

#include "end_of_sequence.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#define OPTION "SS4S_WEBOS_END_OF_SEQUENCE"

static void check_append(SS4S_webOS_EndOfSequence *eos, SS4S_VideoCodec codec, size_t frame_size,
                         const unsigned char *nal, size_t nal_size) {
    unsigned char *frame = malloc(frame_size);
    assert(frame != NULL);
    for (size_t i = 0; i < frame_size; i++) {
        frame[i] = (unsigned char) (i * 7);
    }
    size_t size = frame_size;
    const unsigned char *out = SS4S_webOS_EndOfSequenceAppend(eos, codec, frame, &size);
    assert(out != frame);
    assert(size == frame_size + nal_size);
    assert(memcmp(out, frame, frame_size) == 0);
    assert(memcmp(out + frame_size, nal, nal_size) == 0);
    free(frame);
}

static void check_untouched(SS4S_webOS_EndOfSequence *eos, SS4S_VideoCodec codec, size_t frame_size) {
    const unsigned char frame[4] = {1, 2, 3, 4};
    size_t size = frame_size;
    assert(SS4S_webOS_EndOfSequenceAppend(eos, codec, frame, &size) == frame);
    assert(size == frame_size);
}

int main(void) {
    const unsigned char h264[] = {0, 0, 0, 1, 0x0a}, h265[] = {0, 0, 0, 1, 0x48, 0x01};
    SS4S_webOS_EndOfSequence eos = {0};

    // Not a K5LP TV
    unsetenv(OPTION);
    SS4S_webOS_EndOfSequenceInit(&eos);
    assert(!eos.enabled);
    check_untouched(&eos, SS4S_VIDEO_H264, 4);

    setenv(OPTION, "1", 1);
    SS4S_webOS_EndOfSequenceInit(&eos);
    assert(eos.enabled);
    check_append(&eos, SS4S_VIDEO_H264, 100, h264, sizeof(h264));
    check_append(&eos, SS4S_VIDEO_H265, 100, h265, sizeof(h265));
    // Larger than the buffer, exactly as large, and small again
    check_append(&eos, SS4S_VIDEO_H265, 300000, h265, sizeof(h265));
    check_append(&eos, SS4S_VIDEO_H265, eos.capacity - sizeof(h265), h265, sizeof(h265));
    check_append(&eos, SS4S_VIDEO_H264, 1, h264, sizeof(h264));
    check_untouched(&eos, SS4S_VIDEO_AV1, 4);
    check_untouched(&eos, SS4S_VIDEO_H264, 0);

    // Turned off for the next stream, with the buffer still there
    setenv(OPTION, "0", 1);
    SS4S_webOS_EndOfSequenceInit(&eos);
    assert(!eos.enabled);
    check_untouched(&eos, SS4S_VIDEO_H264, 4);

    SS4S_webOS_EndOfSequenceFree(&eos);
    assert(eos.buffer == NULL);
    return 0;
}
