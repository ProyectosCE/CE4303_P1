#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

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

static int g_status_led_initialized = 0;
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

    delay(ms_off);
}

extern "C" void platform_signal_config_load_error(void) {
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
    status_led_init_once();

    status_led_blink_color(status_led_color_green(), 1000, 250);

    for (int i = 0; i < 3; i++) {
        status_led_blink_color(status_led_color_blue(), 250, 180);
    }
}