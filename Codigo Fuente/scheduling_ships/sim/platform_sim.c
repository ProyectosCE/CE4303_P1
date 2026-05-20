#include "platform/interface.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void platform_log(const char* msg) {
    if (msg == 0) return;

    printf("%s\n", msg);
}

void platform_delay_ms(int ms) {
    if (ms <= 0) return;

    struct timespec request;
    request.tv_sec = ms / 1000;
    request.tv_nsec = (long)(ms % 1000) * 1000000L;

    (void)nanosleep(&request, 0);
}

static int g_platform_canal_direction = -1;

void platform_set_canal_direction(int direction) {
    g_platform_canal_direction = direction;
}

int platform_get_canal_direction(void) {
    return g_platform_canal_direction;
}

void platform_filesystem_init(void) {
    /*
     * En Linux no hay LittleFS.
     * El archivo se lee directamente desde el filesystem normal.
     */
}

int platform_read_text_file(
    const char* path,
    char* out,
    int out_len
) {
    if (path == 0 || out == 0 || out_len <= 1) {
        return -1;
    }

    FILE* file = fopen(path, "rb");

    if (file == 0) {
        return -1;
    }

    size_t total = fread(
        out,
        1u,
        (size_t)(out_len - 1),
        file
    );

    out[total] = '\0';

    fclose(file);

    return (int)total;
}

void platform_leds_init(void) {
    platform_log("[SIM] platform_leds_init");
}

void platform_leds_set(
    int index,
    int duty_0_255
) {
    (void)index;
    (void)duty_0_255;
}

void platform_oled_init(void) {
    platform_log("[SIM] platform_oled_init");
}

void platform_oled_begin_frame(void) {
}

void platform_oled_draw_bitmap(
    int x,
    int y,
    int w,
    int h,
    const unsigned char* bitmap
) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)bitmap;
}

void platform_oled_draw_hline(
    int x,
    int y,
    int w
) {
    (void)x;
    (void)y;
    (void)w;
}

void platform_oled_end_frame(void) {
}

void platform_signal_config_load_error(void) {
    platform_log("[SIM] CONFIG LOAD ERROR: red 1s, orange x3, repeat");
}

void platform_signal_scheduler_error(void) {
    platform_log("[SIM] SCHEDULER ERROR: red 1s, orange, blue, blue, repeat");
}

void platform_signal_config_success(void) {
    platform_log("[SIM] CONFIG SUCCESS: green 1s, blue x3");
}