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

int platform_read_text_file(const char* path, char* out, int out_len) {
    if (path == 0 || out == 0 || out_len <= 1) return -1;

    FILE* f = fopen(path, "rb");
    if (f == 0) return -1;

    size_t n = fread(out, 1, (size_t)(out_len - 1), f);
    out[n] = '\0';

    fclose(f);
    return (int)n;
}

void platform_leds_init(void) {
    // No-op in simulation.
}

void platform_leds_set(int index, int duty_0_255) {
    (void)index;
    (void)duty_0_255;
}
