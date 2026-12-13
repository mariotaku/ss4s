#include "os_version.h"

#include <stdio.h>
#include <string.h>

static int ParseMajorVersion(const char *info);

int SS4S_webOS_GetOSMajorVersion() {
    FILE *f = fopen("/var/run/nyx/os_info.json", "r");
    if (f == NULL) {
        return -1;
    }
    char info[2048];
    size_t len = fread(info, 1, sizeof(info) - 1, f);
    fclose(f);
    info[len] = '\0';
    return ParseMajorVersion(info);
}

static int ParseMajorVersion(const char *info) {
    const char *release = strstr(info, "\"webos_release\"");
    int major;
    if (release == NULL || sscanf(release, "\"webos_release\" : \"%d", &major) != 1) {
        return -1;
    }
    return major;
}
