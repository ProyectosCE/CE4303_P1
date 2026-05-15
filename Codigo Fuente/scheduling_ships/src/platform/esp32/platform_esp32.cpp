#include <Arduino.h>
#include <string.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Adafruit_NeoPixel.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#if defined(APP_CONFIG_SOURCE_SPIFFS)
    #include <FS.h>
    #include <SPIFFS.h>
#elif defined(APP_CONFIG_SOURCE_LITTLEFS)
    #include <FS.h>
    #include <LittleFS.h>
#endif

/**
 * @file platform_esp32.cpp
 * @brief Implementación ESP32 de la interfaz de plataforma.
 *
 * @details
 * Expone funciones C (`extern "C"`) para ser llamadas desde el OS (C puro).
 */

extern "C" {
    #include "../interface.h"
    extern const char g_app_config_ini[];
    extern const unsigned int g_app_config_ini_len;
}

// NeoPixel config: 2 strips (RIGHT and LEFT), 4 pixels each.
// Index mapping must remain compatible with the OS side:
//   platform_leds_set(0..3) -> RIGHT queue strip
//   platform_leds_set(4..7) -> LEFT queue strip
// (The OS already handles any logical/physical inversion it needs.)
#ifndef LEDS_COLA_NEOPIXEL_COUNT
#define LEDS_COLA_NEOPIXEL_COUNT 4
#endif

#ifndef LEDS_COLA_NEOPIXEL_PIN_RIGHT
#define LEDS_COLA_NEOPIXEL_PIN_RIGHT 4
#endif

#ifndef LEDS_COLA_NEOPIXEL_PIN_LEFT
#define LEDS_COLA_NEOPIXEL_PIN_LEFT 5
#endif

#ifndef LEDS_COLA_NEOPIXEL_INTENSITY
// 0..255. Use a conservative default to limit current.
#define LEDS_COLA_NEOPIXEL_INTENSITY 32
#endif

#ifndef OLED_SDA_PIN
#define OLED_SDA_PIN -1
#endif

#ifndef OLED_SCL_PIN
#define OLED_SCL_PIN -1
#endif

static int leds_inited = 0;
static SemaphoreHandle_t g_neopixel_mutex = 0;

static Adafruit_NeoPixel g_leds_right(
    LEDS_COLA_NEOPIXEL_COUNT,
    LEDS_COLA_NEOPIXEL_PIN_RIGHT,
    NEO_GRB + NEO_KHZ800
);

static Adafruit_NeoPixel g_leds_left(
    LEDS_COLA_NEOPIXEL_COUNT,
    LEDS_COLA_NEOPIXEL_PIN_LEFT,
    NEO_GRB + NEO_KHZ800
);

static U8G2_SSD1306_128X64_NONAME_F_HW_I2C g_oled(U8G2_R0, U8X8_PIN_NONE);
static int oled_inited = 0;

extern "C" void platform_log(const char* msg) {
    Serial.println(msg);
}

extern "C" void platform_delay_ms(int ms) {
    delay(ms);
}

extern "C" void platform_leds_init(void) {
    if (leds_inited) return;

    if (g_neopixel_mutex == 0) {
        g_neopixel_mutex = xSemaphoreCreateMutex();
    }

    g_leds_right.begin();
    g_leds_left.begin();

    g_leds_right.clear();
    g_leds_left.clear();

    g_leds_right.show();
    g_leds_left.show();

    leds_inited = 1;
}

static uint32_t neopixel_color_for_priority(
    Adafruit_NeoPixel& strip,
    int priority
) {
    if (priority <= 0) {
        return strip.Color(0, 0, 0);
    }

    const int v = LEDS_COLA_NEOPIXEL_INTENSITY;

    if (priority == 1) {
        // Green
        return strip.Color(0, v, 0);
    }

    if (priority == 2) {
        // Yellow
        return strip.Color(v, v, 0);
    }

    if (priority == 3) {
        // Red
        return strip.Color(v, 0, 0);
    }

    // >= 4: White
    return strip.Color(v, v, v);
}

extern "C" void platform_leds_set(int index, int duty_0_255) {
    if (!leds_inited) {
        platform_leds_init();
    }

    const int total = LEDS_COLA_NEOPIXEL_COUNT * 2;
    if (index < 0 || index >= total) return;

    // In HW we interpret the value as a priority code (0=off).
    int priority = duty_0_255;
    if (priority < 0) priority = 0;

    if (index < LEDS_COLA_NEOPIXEL_COUNT) {
        const int pixel = index;
        g_leds_right.setPixelColor(pixel, neopixel_color_for_priority(g_leds_right, priority));

        // OS updates pixels sequentially; show once at the end.
        if (pixel == (LEDS_COLA_NEOPIXEL_COUNT - 1)) {
            if (g_neopixel_mutex != 0) {
                xSemaphoreTake(g_neopixel_mutex, portMAX_DELAY);
            }
            g_leds_right.show();
            if (g_neopixel_mutex != 0) {
                xSemaphoreGive(g_neopixel_mutex);
            }
        }
    } else {
        const int pixel = index - LEDS_COLA_NEOPIXEL_COUNT;
        g_leds_left.setPixelColor(pixel, neopixel_color_for_priority(g_leds_left, priority));

        if (pixel == (LEDS_COLA_NEOPIXEL_COUNT - 1)) {
            if (g_neopixel_mutex != 0) {
                xSemaphoreTake(g_neopixel_mutex, portMAX_DELAY);
            }
            g_leds_left.show();
            if (g_neopixel_mutex != 0) {
                xSemaphoreGive(g_neopixel_mutex);
            }
        }
    }
}

extern "C" void platform_oled_init(void) {
    if (oled_inited) return;

    if (OLED_SDA_PIN >= 0 && OLED_SCL_PIN >= 0) {
        Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);
    } else {
        Wire.begin();
    }

    g_oled.begin();
    g_oled.setDrawColor(1);
    oled_inited = 1;
}

extern "C" void platform_oled_begin_frame(void) {
    if (!oled_inited) {
        platform_oled_init();
    }
    g_oled.clearBuffer();
}

extern "C" void platform_oled_draw_bitmap(int x, int y, int w, int h, const unsigned char* bitmap) {
    if (bitmap == 0) return;
    if (!oled_inited) {
        platform_oled_init();
    }
    g_oled.drawXBMP(x, y, w, h, bitmap);
}

extern "C" void platform_oled_draw_hline(int x, int y, int w) {
    if (!oled_inited) {
        platform_oled_init();
    }
    g_oled.drawHLine(x, y, w);
}

extern "C" void platform_oled_end_frame(void) {
    if (!oled_inited) {
        platform_oled_init();
    }
    g_oled.sendBuffer();
}

extern "C" int platform_read_text_file(const char* path, char* out, int out_len) {
    if (path == 0 || out == 0 || out_len <= 1) return -1;

#if defined(APP_CONFIG_SOURCE_SPIFFS)
    if (!SPIFFS.begin(true)) return -1;
    File f = SPIFFS.open(path, "r");
    if (!f) return -1;

    int total = 0;
    while (f.available() && total < (out_len - 1)) {
        int c = f.read();
        if (c < 0) break;
        out[total++] = (char)c;
    }
    out[total] = '\0';
    f.close();
    return total;
#elif defined(APP_CONFIG_SOURCE_LITTLEFS)
    if (!LittleFS.begin(true)) return -1;
    File f = LittleFS.open(path, "r");
    if (!f) return -1;

    int total = 0;
    while (f.available() && total < (out_len - 1)) {
        int c = f.read();
        if (c < 0) break;
        out[total++] = (char)c;
    }
    out[total] = '\0';
    f.close();
    return total;
#else
    unsigned int n = g_app_config_ini_len;
    if (n > (unsigned int)(out_len - 1)) {
        n = (unsigned int)(out_len - 1);
    }
    memcpy(out, g_app_config_ini, n);
    out[n] = '\0';
    return (int)n;
#endif
}