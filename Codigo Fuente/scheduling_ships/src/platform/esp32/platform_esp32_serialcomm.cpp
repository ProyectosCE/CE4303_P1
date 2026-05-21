#include <Arduino.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <string.h>

extern "C" {
    #include "../interface.h"
}

#ifndef PLATFORM_SERIALCOMM_RX_MAX
#define PLATFORM_SERIALCOMM_RX_MAX 512
#endif

static int g_serialcomm_initialized = 0;
static SemaphoreHandle_t g_serialcomm_mutex = 0;

static char g_serialcomm_rx_buffer[PLATFORM_SERIALCOMM_RX_MAX];
static int g_serialcomm_rx_len = 0;

static void serialcomm_mutex_init_once(void) {
    if (g_serialcomm_mutex == 0) {
        g_serialcomm_mutex = xSemaphoreCreateMutex();
    }
}

extern "C" void platform_serialcomm_init(void) {
    if (g_serialcomm_initialized) {
        return;
    }

    serialcomm_mutex_init_once();

    g_serialcomm_rx_len = 0;
    g_serialcomm_initialized = 1;

    platform_log("SERIAL_COMM: platform initialized");
}

extern "C" int platform_serialcomm_write_line(
    const char* line
) {
    if (line == 0) {
        return 0;
    }

    if (!g_serialcomm_initialized) {
        platform_serialcomm_init();
    }

    if (g_serialcomm_mutex != 0) {
        xSemaphoreTake(g_serialcomm_mutex, portMAX_DELAY);
    }

    Serial.println(line);

    if (g_serialcomm_mutex != 0) {
        xSemaphoreGive(g_serialcomm_mutex);
    }

    return 1;
}

extern "C" int platform_serialcomm_read_line(
    char* out,
    int out_len
) {
    if (out == 0 || out_len <= 1) {
        return 0;
    }

    if (!g_serialcomm_initialized) {
        platform_serialcomm_init();
    }

    while (Serial.available() > 0) {
        int raw = Serial.read();

        if (raw < 0) {
            break;
        }

        char c = (char)raw;

        if (c == '\r') {
            continue;
        }

        if (c == '\n') {
            if (g_serialcomm_rx_len <= 0) {
                continue;
            }

            int copy_len = g_serialcomm_rx_len;

            if (copy_len > out_len - 1) {
                copy_len = out_len - 1;
            }

            memcpy(
                out,
                g_serialcomm_rx_buffer,
                (size_t)copy_len
            );

            out[copy_len] = '\0';

            g_serialcomm_rx_len = 0;

            return 1;
        }

        if (g_serialcomm_rx_len < PLATFORM_SERIALCOMM_RX_MAX - 1) {
            g_serialcomm_rx_buffer[g_serialcomm_rx_len++] = c;
            g_serialcomm_rx_buffer[g_serialcomm_rx_len] = '\0';
        } else {
            /*
             * Línea demasiado larga: se descarta para no procesar JSON roto.
             */
            g_serialcomm_rx_len = 0;
        }
    }

    return 0;
}