#pragma once

#include "ss4s/modapi.h"

/* Runs on the calling thread, inside the driver call it is named after */
typedef void (SS4S_TestDriverHook)(const SS4S_LibraryContext *lib, SS4S_Player *player);

/* Exported by ss4s-test-driver as SS4S_TestDriver */
typedef struct SS4S_TestDriverHooks {
    SS4S_TestDriverHook *videoOpen;
    SS4S_TestDriverHook *videoClose;
} SS4S_TestDriverHooks;
