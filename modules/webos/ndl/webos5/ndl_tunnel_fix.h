#pragma once

#include <NDL_directmedia_v2.h>

/**
 * Call once, when the module is opened and before NDL builds any pipeline. Does nothing unless the Realtek audio
 * library is there. Where the race described in ndl_tunnel_fix.c doesn't happen, the early tunnel mode is a harmless
 * no-op.
 */
void SS4S_NDL_webOS5_TunnelFixInstall(void);

/**
 * Call before every NDL_DirectMediaLoad, so the fix only applies to a load that would lose its surround channels.
 */
void SS4S_NDL_webOS5_TunnelFixBeforeLoad(const NDL_DIRECTMEDIA_DATA_INFO_T *info);
