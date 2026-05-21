#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <stdint.h>

extern "C" {
    #include "../interface.h"
}

#ifndef INTERNAL_LED_PIN
    #if defined(RGB_BUILTIN)
        #define INTERNAL_LED_PIN RGB_BUILTIN
    #elif defined(PIN_NEOPIXEL)
        #define INTERNAL_LED_PIN PIN_NEOPIXEL
    #elif defined(NEOPIXEL_PIN)
        #define INTERNAL_LED_PIN NEOPIXEL_PIN
    #else
        #define INTERNAL_LED_PIN -1
    #endif
#endif

#ifndef INTERNAL_LED_INTENSITY
#define INTERNAL_LED_INTENSITY 16
#endif

/*
 * Valores esperados:
 *   SHIP_DIRECTION_LTR normalmente es 0
 *   SHIP_DIRECTION_RTL normalmente es 1
 *
 * Si sus enums tienen otros valores, ajuste estos defines.
 */
#ifndef STATUS_LED_DIR_LTR
#define STATUS_LED_DIR_LTR 0
#endif

#ifndef STATUS_LED_DIR_RTL
#define STATUS_LED_DIR_RTL 1
#endif

#ifndef STATUS_LED_DIR_NONE
#define STATUS_LED_DIR_NONE -1
#endif

static int g_status_led_initialized = 0;
static int g_status_led_runtime_enabled = 0;

static int g_status_led_intrusion_active = 0;
static int g_status_led_canal_direction = STATUS_LED_DIR_NONE;

static int g_status_led_last_color_valid = 0;
static uint32_t g_status_led_last_color = 0;

static SemaphoreHandle_t g_status_led_mutex = 0;

static Adafruit_NeoPixel g_status_led(
    1,
    INTERNAL_LED_PIN,
    NEO_GRB + NEO_KHZ800
);

static void status_led_init_once(void) {
    if (g_status_led_initialized) {
        return;
    }

    g_status_led_initialized = 1;

    if (INTERNAL_LED_PIN < 0) {
        return;
    }

    if (g_status_led_mutex == 0) {
        g_status_led_mutex = xSemaphoreCreateMutex();
    }

    g_status_led.begin();
    g_status_led.clear();
    g_status_led.show();

    g_status_led_last_color_valid = 0;
}

static uint32_t status_led_color_red(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(v, 0, 0);
}

static uint32_t status_led_color_orange(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(v, v / 2, 0);
}

static uint32_t status_led_color_green(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(0, v, 0);
}

static uint32_t status_led_color_blue(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(0, 0, v);
}

static uint32_t status_led_color_white(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(v, v, v);
}

static void status_led_set_fixed_color(uint32_t color) {
    status_led_init_once();

    if (INTERNAL_LED_PIN < 0) {
        return;
    }

    if (
        g_status_led_last_color_valid &&
        g_status_led_last_color == color
    ) {
        return;
    }

    if (g_status_led_mutex != 0) {
        xSemaphoreTake(g_status_led_mutex, portMAX_DELAY);
    }

    g_status_led.setPixelColor(0, color);
    g_status_led.show();

    if (g_status_led_mutex != 0) {
        xSemaphoreGive(g_status_led_mutex);
    }

    g_status_led_last_color = color;
    g_status_led_last_color_valid = 1;
}

static uint32_t status_led_runtime_color(void) {
    /*
     * Prioridad máxima visual:
     * si hay intrusión, no importa la dirección.
     */
    if (g_status_led_intrusion_active) {
        return status_led_color_white();
    }

    if (g_status_led_canal_direction == STATUS_LED_DIR_LTR) {
        return status_led_color_green();
    }

    if (g_status_led_canal_direction == STATUS_LED_DIR_RTL) {
        return status_led_color_red();
    }

    /*
     * Canal sin dirección / vacío / desconocido.
     * Se mantiene encendido para indicar sistema vivo.
     */
    return status_led_color_blue();
}

static void status_led_refresh_runtime(void) {
    if (!g_status_led_runtime_enabled) {
        return;
    }

    status_led_set_fixed_color(
        status_led_runtime_color()
    );
}

static void status_led_blink_color(
    uint32_t color,
    int ms_on,
    int ms_off
) {
    status_led_init_once();

    if (INTERNAL_LED_PIN < 0) {
        delay(ms_on + ms_off);
        return;
    }

    if (g_status_led_mutex != 0) {
        xSemaphoreTake(g_status_led_mutex, portMAX_DELAY);
    }

    g_status_led.setPixelColor(0, color);
    g_status_led.show();

    if (g_status_led_mutex != 0) {
        xSemaphoreGive(g_status_led_mutex);
    }

    delay(ms_on);

    if (g_status_led_mutex != 0) {
        xSemaphoreTake(g_status_led_mutex, portMAX_DELAY);
    }

    g_status_led.clear();
    g_status_led.show();

    if (g_status_led_mutex != 0) {
        xSemaphoreGive(g_status_led_mutex);
    }

    g_status_led_last_color_valid = 0;

    delay(ms_off);
}

extern "C" void platform_status_led_start_runtime(void) {
    status_led_init_once();

    g_status_led_runtime_enabled = 1;

    status_led_refresh_runtime();

    platform_log("STATUS_LED: runtime started");
}

extern "C" void platform_status_led_set_intrusion_active(int active) {
    g_status_led_intrusion_active = active ? 1 : 0;

    status_led_refresh_runtime();
}

extern "C" void platform_status_led_set_canal_direction(int direction) {
    g_status_led_canal_direction = direction;

    status_led_refresh_runtime();
}

extern "C" void platform_signal_config_load_error(void) {
    g_status_led_runtime_enabled = 0;

    status_led_init_once();

    for (;;) {
        status_led_blink_color(status_led_color_red(), 1000, 250);

        for (int i = 0; i < 3; i++) {
            status_led_blink_color(status_led_color_orange(), 250, 180);
        }

        delay(1000);
    }
}

extern "C" void platform_signal_scheduler_error(void) {
    g_status_led_runtime_enabled = 0;

    status_led_init_once();

    for (;;) {
        status_led_blink_color(status_led_color_red(), 1000, 250);
        status_led_blink_color(status_led_color_orange(), 250, 180);
        status_led_blink_color(status_led_color_blue(), 250, 180);
        status_led_blink_color(status_led_color_blue(), 250, 180);

        delay(1000);
    }
}

extern "C" void platform_signal_config_success(void) {
    g_status_led_runtime_enabled = 0;

    status_led_init_once();

    status_led_blink_color(status_led_color_green(), 1000, 250);

    for (int i = 0; i < 3; i++) {
        status_led_blink_color(status_led_color_blue(), 250, 180);
    }

    /*
     * No iniciamos runtime aquí automáticamente.
     * Lo inicia main.cpp después del success para dejar claro el flujo.
     */
}