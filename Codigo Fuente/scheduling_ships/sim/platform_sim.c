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
    platform_status_led_set_canal_direction(direction);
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

void platform_test_hw_init_output(void) {
    platform_log("[SIM] HW_TEST: RIGHT strip one-by-one");
    platform_log("[SIM] HW_TEST: LEFT strip one-by-one");
    platform_log("[SIM] HW_TEST: both strips full ON");
    platform_log("[SIM] HW_TEST: both strips OFF");
}

void platform_oled_show_boot_message(
    const char* line1,
    const char* line2,
    const char* line3
) {
    platform_log("[SIM] OLED boot message:");
    platform_log(line1 != 0 ? line1 : "");
    platform_log(line2 != 0 ? line2 : "");
    platform_log(line3 != 0 ? line3 : "");
}

void platform_leds_write_queues(
    const int* right_values,
    const int* left_values,
    int count
) {
    if (right_values == 0 || left_values == 0 || count <= 0) {
        return;
    }

    printf("[SIM] LED_QUEUES: right_prio=[");

    for (int i = 0; i < count; i++) {
        printf("%s%d", (i == 0) ? "" : ",", right_values[i]);
    }

    printf("] left_prio=[");

    for (int i = 0; i < count; i++) {
        printf("%s%d", (i == 0) ? "" : ",", left_values[i]);
    }

    printf("]\n");
}

void platform_oled_draw_text(int x, int y, const char* text) {
    (void)x;
    (void)y;
    (void)text;
}

void platform_oled_draw_vline(int x, int y, int h) {
    (void)x;
    (void)y;
    (void)h;
}

void platform_oled_draw_box(int x, int y, int w, int h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}

void platform_oled_draw_frame(int x, int y, int w, int h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}

void platform_ultrasonic_start(void) {
    platform_log("[SIM] platform_ultrasonic_start: disabled");
}

void platform_status_led_start_runtime(void) {
    platform_log("[SIM] STATUS_LED: runtime started");
}

void platform_status_led_set_intrusion_active(int active) {
    char msg[96];

    snprintf(
        msg,
        sizeof(msg),
        "[SIM] STATUS_LED: intrusion_active=%d",
        active ? 1 : 0
    );

    platform_log(msg);
}

void platform_status_led_set_canal_direction(int direction) {
    char msg[96];

    snprintf(
        msg,
        sizeof(msg),
        "[SIM] STATUS_LED: canal_direction=%d",
        direction
    );

    platform_log(msg);
}

void platform_serialcomm_init(void) {
    platform_log("[SIM] SERIAL_COMM: initialized");
}

int platform_serialcomm_write_line(
    const char* line
) {
    if (line == 0) {
        return 0;
    }

    printf("%s\n", line);

    return 1;
}

int platform_serialcomm_read_line(
    char* out,
    int out_len
) {
    (void)out;
    (void)out_len;

    /*
     * No bloqueamos stdin en simulación.
     * La lectura bidireccional real la haremos luego si se necesita.
     */
    return 0;
}

void platform_leds_signal_collision_error(void) {
    platform_log("[SIM] LED_STRIPS: COLLISION ERROR all red");
}

void platform_oled_show_collision_error(void) {
    platform_log("[SIM] OLED: EL sistema fallo, dos barcos colisionaron");
}

void platform_signal_collision_error(
    int ship_a_id,
    int ship_b_id,
    int position
) {
    char msg[160];

    snprintf(
        msg,
        sizeof(msg),
        "[SIM] COLLISION_FATAL: ship_a=%d ship_b=%d position=%d",
        ship_a_id,
        ship_b_id,
        position
    );

    platform_log(msg);
    platform_leds_signal_collision_error();
    platform_oled_show_collision_error();

    /*
     * En SIM no hacemos loop infinito para que el test pueda fallar/terminar.
     */
}

void platform_ultrasonic_start(void) {
    platform_log("[SIM] ULTRASONIC: start");
}

void platform_ultrasonic_stop(void) {
    platform_log("[SIM] ULTRASONIC: stop");
}