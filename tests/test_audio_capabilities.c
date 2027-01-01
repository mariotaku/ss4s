/* Fields a driver doesn't set must come back zeroed, whatever was in the caller's struct. */

#undef NDEBUG

#include <assert.h>
#include <dlfcn.h>
#include <string.h>

#include "ss4s.h"

int main(int argc, char *argv[]) {
    // Opened by path first, so ss4s finds it by name afterwards
    assert(dlopen(TEST_DRIVER_MODULE, RTLD_NOW) != NULL);
    SS4S_Config config = {.audioDriver = "test-driver", .videoDriver = "test-driver"};
    assert(SS4S_Init(argc, argv, &config) == 0);

    SS4S_AudioCapabilities capabilities;
    memset(&capabilities, 0xAA, sizeof(capabilities));
    assert(SS4S_GetAudioCapabilities(&capabilities));
    assert(capabilities.maxChannels == 2);
    static const SS4S_OpusLayout none;
    assert(memcmp(&capabilities.opusSurroundLayout, &none, sizeof(none)) == 0);

    SS4S_Quit();
    return 0;
}
