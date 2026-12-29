#include "end_of_sequence.h"
#include "read_machine_name.h"

#include <stdlib.h>
#include <string.h>

void SS4S_webOS_EndOfSequenceInit(SS4S_webOS_EndOfSequence *eos) {
    const char *option = getenv("SS4S_WEBOS_END_OF_SEQUENCE");
    if (option != NULL && option[0] != '\0') {
        eos->enabled = strcmp(option, "0") != 0;
        return;
    }
    char machine_name[16] = {0};
    eos->enabled = SS4S_webOS_ReadMachineName(machine_name, sizeof(machine_name)) == 0 &&
                   strncmp(machine_name, "k5lp", 4) == 0;
}

const unsigned char *SS4S_webOS_EndOfSequenceAppend(SS4S_webOS_EndOfSequence *eos, SS4S_VideoCodec codec,
                                                    const unsigned char *data, size_t *size) {
    static const unsigned char h264[] = {0x00, 0x00, 0x00, 0x01, 0x0a};
    static const unsigned char h265[] = {0x00, 0x00, 0x00, 0x01, 0x48, 0x01};
    const unsigned char *nal;
    size_t nal_size;
    if (!eos->enabled || *size == 0) {
        return data;
    }
    switch (codec) {
        case SS4S_VIDEO_H264:
            nal = h264;
            nal_size = sizeof(h264);
            break;
        case SS4S_VIDEO_H265:
            nal = h265;
            nal_size = sizeof(h265);
            break;
        default:
            return data;
    }
    size_t needed = *size + nal_size;
    if (eos->capacity < needed) {
        // Leave room for larger frames, so this only happens a few times
        size_t capacity = needed * 2;
        unsigned char *buffer = realloc(eos->buffer, capacity);
        if (buffer == NULL) {
            return data;
        }
        eos->buffer = buffer;
        eos->capacity = capacity;
    }
    memcpy(eos->buffer, data, *size);
    memcpy(eos->buffer + *size, nal, nal_size);
    *size = needed;
    return eos->buffer;
}

void SS4S_webOS_EndOfSequenceFree(SS4S_webOS_EndOfSequence *eos) {
    free(eos->buffer);
    eos->buffer = NULL;
    eos->capacity = 0;
    eos->enabled = false;
}
