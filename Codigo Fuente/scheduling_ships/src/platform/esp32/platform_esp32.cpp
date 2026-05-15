#include <Arduino.h>
#include <string.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Adafruit_NeoPixel.h>

// ESP32 (IDF) headers for IRAM-safe GPIO ISR
#include <driver/gpio.h>
#include <esp_cpu.h>
#include <esp32/clk.h>
#include <esp_intr_alloc.h>
#include <rom/ets_sys.h>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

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

// Called from platform task (never from ISR) when intrusion state changes.
extern "C" void app_on_ultrasonic_intrusion_changed(int active);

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

// Ultrasonic sensor (HC-SR04P)
#ifndef ULTRASONIC_TRIGGER_PIN
#define ULTRASONIC_TRIGGER_PIN -1
#endif

#ifndef ULTRASONIC_ECHO_PIN
#define ULTRASONIC_ECHO_PIN -1
#endif

#ifndef ULTRASONIC_NEAR_THRESHOLD_CM
#define ULTRASONIC_NEAR_THRESHOLD_CM 8
#endif

#ifndef ULTRASONIC_CLEAR_THRESHOLD_CM
#define ULTRASONIC_CLEAR_THRESHOLD_CM 10
#endif

#ifndef ULTRASONIC_FILTER_WINDOW
#define ULTRASONIC_FILTER_WINDOW 10
#endif

#ifndef ULTRASONIC_NEAR_MIN_HITS
#define ULTRASONIC_NEAR_MIN_HITS 6
#endif

#ifndef ULTRASONIC_CLEAR_MIN_HITS
#define ULTRASONIC_CLEAR_MIN_HITS 6
#endif

#ifndef ULTRASONIC_MEASURE_PERIOD_MS
#define ULTRASONIC_MEASURE_PERIOD_MS 60
#endif

// Timeout for waiting a FALLING edge after we trigger.
// Keep reasonably small to avoid stalling the task.
#ifndef ULTRASONIC_ECHO_TIMEOUT_MS
#define ULTRASONIC_ECHO_TIMEOUT_MS 10
#endif

static TaskHandle_t g_ultrasonic_task = 0;
static QueueHandle_t g_ultrasonic_queue = 0;

static volatile uint32_t g_echo_start_ccount = 0;
static volatile int g_echo_wait_falling = 0;

static uint32_t g_cycles_per_us = 0;

static void IRAM_ATTR ultrasonic_echo_isr(void* arg) {
    const gpio_num_t pin = (gpio_num_t)(intptr_t)arg;
    const int level = gpio_get_level(pin);
    const uint32_t now_ccount = esp_cpu_get_ccount();

    if (level) {
        g_echo_start_ccount = now_ccount;
        g_echo_wait_falling = 1;
        return;
    }

    if (!g_echo_wait_falling) {
        return;
    }

    const uint32_t cycles = now_ccount - g_echo_start_ccount;
    g_echo_wait_falling = 0;

    BaseType_t hp_task_woken = pdFALSE;
    if (g_ultrasonic_queue != 0) {
        (void)xQueueSendFromISR(g_ultrasonic_queue, &cycles, &hp_task_woken);
    }
    if (hp_task_woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

static float cycles_to_distance_cm(uint32_t cycles) {
    if (g_cycles_per_us == 0) {
        return -1.0f;
    }

    const float duration_us = (float)cycles / (float)g_cycles_per_us;
    // HC-SR04P: dist_cm ≈ duration_us / 58
    return duration_us / 58.0f;
}

static void ultrasonic_trigger_pulse(void) {
    if (ULTRASONIC_TRIGGER_PIN < 0) return;

    // Ensure a clean 10us HIGH pulse.
    gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 0);
    ets_delay_us(2);
    gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 1);
    ets_delay_us(10);
    gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 0);
}

static void ultrasonic_task(void* arg) {
    (void)arg;

    float window[ULTRASONIC_FILTER_WINDOW];
    for (int i = 0; i < ULTRASONIC_FILTER_WINDOW; i++) {
        window[i] = 1000.0f;
    }

    int w_idx = 0;
    int intrusion_active = 0;

    TickType_t last_wake = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(ULTRASONIC_MEASURE_PERIOD_MS));

        // If ECHO is stuck HIGH (missing FALLING), don't trigger new pulses.
        if (g_echo_wait_falling) {
            continue;
        }

        // Flush stale queue entries (keep the newest behavior).
        if (g_ultrasonic_queue != 0) {
            uint32_t tmp = 0;
            while (xQueueReceive(g_ultrasonic_queue, &tmp, 0) == pdTRUE) {
                // discard
            }
        }

        ultrasonic_trigger_pulse();

        uint32_t cycles = 0;
        float dist_cm = 1000.0f; // default: far

        if (g_ultrasonic_queue != 0 &&
            xQueueReceive(
                g_ultrasonic_queue,
                &cycles,
                pdMS_TO_TICKS(ULTRASONIC_ECHO_TIMEOUT_MS)
            ) == pdTRUE) {
            dist_cm = cycles_to_distance_cm(cycles);
            if (!(dist_cm > 0.0f)) {
                dist_cm = 1000.0f;
            }
        }

        window[w_idx] = dist_cm;
        w_idx = (w_idx + 1) % ULTRASONIC_FILTER_WINDOW;

        int near_hits = 0;
        int clear_hits = 0;

        for (int i = 0; i < ULTRASONIC_FILTER_WINDOW; i++) {
            const float d = window[i];

            if (d <= (float)ULTRASONIC_NEAR_THRESHOLD_CM) {
                near_hits++;
            }

            if (d >= (float)ULTRASONIC_CLEAR_THRESHOLD_CM) {
                clear_hits++;
            }
        }

        int new_active = intrusion_active;

        if (!intrusion_active) {
            if (near_hits >= ULTRASONIC_NEAR_MIN_HITS) {
                new_active = 1;
            }
        } else {
            // While ECHO is stuck HIGH, we must not clear.
            if (!g_echo_wait_falling && clear_hits >= ULTRASONIC_CLEAR_MIN_HITS) {
                new_active = 0;
            }
        }

        if (new_active != intrusion_active) {
            intrusion_active = new_active;
            app_on_ultrasonic_intrusion_changed(intrusion_active ? 1 : 0);
        }
    }
}

extern "C" void platform_ultrasonic_start(void) {
    static int started = 0;
    if (started) return;
    started = 1;

    if (ULTRASONIC_TRIGGER_PIN < 0 || ULTRASONIC_ECHO_PIN < 0) {
        return;
    }

    const uint32_t cpu_hz = (uint32_t)esp_clk_cpu_freq();
    g_cycles_per_us = cpu_hz / 1000000u;
    if (g_cycles_per_us == 0) {
        g_cycles_per_us = 1;
    }

    // Configure GPIOs
    gpio_config_t trig_cfg;
    memset(&trig_cfg, 0, sizeof(trig_cfg));
    trig_cfg.pin_bit_mask = 1ULL << ULTRASONIC_TRIGGER_PIN;
    trig_cfg.mode = GPIO_MODE_OUTPUT;
    trig_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    trig_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    trig_cfg.intr_type = GPIO_INTR_DISABLE;
    (void)gpio_config(&trig_cfg);
    gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 0);

    gpio_config_t echo_cfg;
    memset(&echo_cfg, 0, sizeof(echo_cfg));
    echo_cfg.pin_bit_mask = 1ULL << ULTRASONIC_ECHO_PIN;
    echo_cfg.mode = GPIO_MODE_INPUT;
    echo_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    echo_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    echo_cfg.intr_type = GPIO_INTR_ANYEDGE;
    (void)gpio_config(&echo_cfg);

    // Install ISR service in IRAM.
    (void)gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    (void)gpio_isr_handler_add(
        (gpio_num_t)ULTRASONIC_ECHO_PIN,
        ultrasonic_echo_isr,
        (void*)(intptr_t)ULTRASONIC_ECHO_PIN
    );

    if (g_ultrasonic_queue == 0) {
        g_ultrasonic_queue = xQueueCreate(8, sizeof(uint32_t));
    }

    if (g_ultrasonic_task == 0) {
        xTaskCreatePinnedToCore(
            ultrasonic_task,
            "ultra",
            4096,
            0,
            2,
            &g_ultrasonic_task,
            1
        );
    }
}