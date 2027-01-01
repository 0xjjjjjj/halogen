// Item 53: force-included into granite-util on macOS, which has no clock_nanosleep.
#pragma once
#include <errno.h>
#include <stdint.h>
#include <time.h>

#ifndef TIMER_ABSTIME
#define TIMER_ABSTIME 1
static inline int halogen_clock_nanosleep(clockid_t clk, int flags, const struct timespec *ts,
                                          struct timespec *rem)
{
    struct timespec now = {0, 0};
    struct timespec rel = *ts;
    if (flags & TIMER_ABSTIME)
    {
        clock_gettime(clk, &now);
        int64_t ns = (int64_t(ts->tv_sec) - now.tv_sec) * 1000000000ll + (ts->tv_nsec - now.tv_nsec);
        if (ns <= 0)
            return 0;
        rel.tv_sec = time_t(ns / 1000000000ll);
        rel.tv_nsec = long(ns % 1000000000ll);
    }
    return nanosleep(&rel, rem) == 0 ? 0 : errno;
}
#define clock_nanosleep halogen_clock_nanosleep
#endif
