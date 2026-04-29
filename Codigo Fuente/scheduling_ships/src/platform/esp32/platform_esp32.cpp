#include <Arduino.h>
#include <string.h>
#include <driver/gpio.h>
#include <Wire.h>
#include <U8g2lib.h>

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

#ifndef LEDS_COLA_PINS
// Order: LEFT pos1..4, then RIGHT pos1..4 (front -> rear).
#define LEDS_COLA_PINS 42, 41, 40, 39, 4, 5, 6, 7
#endif

#ifndef OLED_SDA_PIN
#define OLED_SDA_PIN -1
#endif

#ifndef OLED_SCL_PIN
#define OLED_SCL_PIN -1
#endif

// Adjust pins to your wiring if needed.
static const int k_led_pins[] = { LEDS_COLA_PINS };
static const int k_led_count = (int)(sizeof(k_led_pins) / sizeof(k_led_pins[0]));
static const int k_led_pwm_freq_hz = 5000;
static const int k_led_pwm_res_bits = 8;
static int leds_inited = 0;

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

    for (int i = 0; i < k_led_count; i++) {
        int pin = k_led_pins[i];
        ledcSetup(i, k_led_pwm_freq_hz, k_led_pwm_res_bits);
        if (!GPIO_IS_VALID_OUTPUT_GPIO(pin)) {
            Serial.printf("LEDS: pin %d invalido, se omite\n", pin);
            continue;
        }
        ledcAttachPin(pin, i);
        ledcWrite(i, 0);
    }

    leds_inited = 1;
}

extern "C" void platform_leds_set(int index, int duty_0_255) {
    if (!leds_inited) {
        platform_leds_init();
    }

    if (index < 0 || index >= k_led_count) return;

    int duty = duty_0_255;
    if (duty < 0) duty = 0;
    if (duty > 255) duty = 255;

    ledcWrite(index, duty);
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