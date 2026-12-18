#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "ndl_pts.h"

static void check_eq(uint64_t actual, uint64_t expected, const char *label) {
    if (actual != expected) {
        fprintf(stderr, "FAIL [%s]: expected %llu, got %llu\n",
                label, (unsigned long long) expected, (unsigned long long) actual);
        abort();
    }
}

int main(void) {
    // Well below the old 32-bit limit (INT32_MAX / 1000 = 2,147,483 s)
    {
        struct timespec base = {.tv_sec = 100, .tv_nsec = 250000000};
        struct timespec now = {.tv_sec = 105, .tv_nsec = 750000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 5500ULL, "below limit normal");
    }

    // Just below the old 32-bit limit: both base and now fit in signed 32-bit ms
    // (2,147,483 * 1000 + 647 == INT32_MAX)
    {
        struct timespec base = {.tv_sec = 2147482, .tv_nsec = 500000000};
        struct timespec now = {.tv_sec = 2147483, .tv_nsec = 647000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 1147ULL, "just below INT32_MAX ms");
    }

    // Crossing the exact signed 32-bit ms boundary: INT32_MAX ms -> INT32_MAX + 1 ms
    {
        struct timespec base = {.tv_sec = 2147483, .tv_nsec = 647000000};
        struct timespec now = {.tv_sec = 2147483, .tv_nsec = 648000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 1ULL, "cross INT32_MAX ms");
    }

    // Crossing INT32_MAX / 1000 = 2,147,483 seconds (~24.855 days uptime)
    // In 32-bit signed time_t math, 2147484 * 1000 overflows INT32_MAX.
    {
        struct timespec base = {.tv_sec = 2147483, .tv_nsec = 500000000};
        struct timespec now = {.tv_sec = 2147484, .tv_nsec = 750000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 1250ULL, "cross INT32_MAX/1000");
    }

    // Strictly above the old 32-bit limit: both base and now exceed INT32_MAX / 1000 s
    {
        struct timespec base = {.tv_sec = 2147484, .tv_nsec = 0};
        struct timespec now = {.tv_sec = 2147485, .tv_nsec = 250000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 1250ULL, "just above INT32_MAX/1000");
    }

    // Near INT32_MAX seconds (~68 years of 32-bit time_t)
    {
        struct timespec base = {.tv_sec = INT32_MAX - 7, .tv_nsec = 900000000};
        struct timespec now = {.tv_sec = INT32_MAX, .tv_nsec = 100000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 6200ULL, "near INT32_MAX");
    }

    // Nanosecond borrow across second boundary above 24.8 days
    {
        struct timespec base = {.tv_sec = 2147485, .tv_nsec = 999000000};
        struct timespec now = {.tv_sec = 2147486, .tv_nsec = 1000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 2ULL, "nsec borrow");
    }

    // Sub-millisecond truncation
    {
        struct timespec base = {.tv_sec = 2147485, .tv_nsec = 1999999};
        struct timespec now = {.tv_sec = 2147485, .tv_nsec = 2000001};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 1ULL, "sub-ms truncation");
    }

    // Equal timestamps
    {
        struct timespec t = {.tv_sec = 3000000, .tv_nsec = 123456789};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(t, t), 0ULL, "equal timestamps");
    }

    // now < base clamps to 0 instead of unsigned underflow
    {
        struct timespec base = {.tv_sec = 3000000, .tv_nsec = 500000000};
        struct timespec now = {.tv_sec = 2999999, .tv_nsec = 500000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 0ULL, "now before base");
    }

    // Zero base with large uptime (> UINT32_MAX ms when tv_sec > 4,294,967)
    {
        struct timespec base = {.tv_sec = 0, .tv_nsec = 0};
        struct timespec now = {.tv_sec = 5000000, .tv_nsec = 123000000};
        check_eq(SS4S_NDL_webOS5_PtsFromTimespecs(now, base), 5000000123ULL, "zero base > UINT32_MAX ms");
    }

    return 0;
}
