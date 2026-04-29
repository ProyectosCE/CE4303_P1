#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <time.h>
#include "../src/platform/interface.h"

void platform_log(const char* msg) {
    printf("%s\n", msg);
}

void platform_delay_ms(int ms) {
    if (ms <= 0) return;

    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;

    (void)nanosleep(&ts, 0);
}
