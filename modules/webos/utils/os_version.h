#pragma once

/**
 * Reads the major version of webOS from webos_release in the nyx OS info file.
 * @return Major version, or -1 if the file or the field can't be read
 */
int SS4S_webOS_GetOSMajorVersion();
