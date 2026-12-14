#pragma once

#include <stdbool.h>

/**
 * Put this module in the process' global symbol scope, so the tunnel mode interposers below win over
 * libgstrtkaudio for the GStreamer plugins that libNDL loads later.
 */
bool SS4S_NDL_webOS5_TunnelFixInstall(void);

/**
 * Call before every NDL_DirectMediaLoad. When enabled, the audio sink sees tunnel mode until the decoder sets it.
 */
void SS4S_NDL_webOS5_TunnelFixArm(bool enabled);
