/*
 * Stands in for ss4s-ndl-webos5.so: the tunnel mode fix alone, in a library the test opens the way ss4s opens a
 * module.
 */
#include <stddef.h>

#include "ndl_logging.h"

SS4S_LoggingFunction *SS4S_NDL_webOS5_Log = NULL;

#include "ndl_tunnel_fix.c"
