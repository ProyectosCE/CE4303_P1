#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Adafruit_NeoPixel.h>

#include "io/leds_cola.h"
#include "io/oled_canal.h"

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

#if defined(APP_CONFIG_SOURCE_LITTLEFS)
    #include <FS.h>
    #include <LittleFS.h>

    extern const uint8_t app_config_ini_start[] asm("_binary_data_app_config_ini_start");
    extern const uint8_t app_config_ini_end[] asm("_binary_data_app_config_ini_end");

    static int g_littlefs_mounted = 0;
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
}

// Called from platform task (never from ISR) when intrusion state changes.
extern "C" void app_on_ultrasonic_intrusion_changed(int active);

extern "C" int leds_cola_get_snapshots(
    leds_cola_snapshot_t* left_out,
    leds_cola_snapshot_t* right_out
);

extern "C" int oled_canal_get_last_snapshot_list(
    int* canal_len_out,
    oled_canal_snapshot_list_t* list_out
);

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

// ---- LED interno (RGB / NeoPixel) según dirección del canal ----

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
// 0..255, tenue por defecto.
#define INTERNAL_LED_INTENSITY 16
#endif

static int g_internal_led_inited = 0;
static int g_internal_led_last_dir = 0x7fffffff;

static Adafruit_NeoPixel g_internal_led(
    1,
    INTERNAL_LED_PIN,
    NEO_GRB + NEO_KHZ800
);

static void internal_led_init_once(void) {
    if (g_internal_led_inited) return;
    g_internal_led_inited = 1;

    if (INTERNAL_LED_PIN < 0) {
        return;
    }

    // Reuse the same mutex used by the external strips.
    if (g_neopixel_mutex == 0) {
        g_neopixel_mutex = xSemaphoreCreateMutex();
    }

    g_internal_led.begin();
    g_internal_led.clear();
    g_internal_led.show();
}

static uint32_t internal_led_color_for_dir(int dir) {
    const int v = INTERNAL_LED_INTENSITY;

    // DIR_LEFT_TO_RIGHT (0): hacia la derecha
    if (dir == 0) {
        return g_internal_led.Color(0, v, 0); // Green tenue
    }

    // DIR_RIGHT_TO_LEFT (1): hacia la izquierda
    if (dir == 1) {
        return g_internal_led.Color(v, 0, 0); // Red tenue
    }

    // FLOW_DIR_NONE (-1) o desconocido: blanco tenue
    return g_internal_led.Color(v, v, v);
}

static void internal_led_update_if_needed(void) {
    internal_led_init_once();
    if (INTERNAL_LED_PIN < 0) return;

    const int dir = platform_get_canal_direction();
    if (dir == g_internal_led_last_dir) return;
    g_internal_led_last_dir = dir;

    g_internal_led.setPixelColor(0, internal_led_color_for_dir(dir));

    if (g_neopixel_mutex != 0) {
        xSemaphoreTake(g_neopixel_mutex, portMAX_DELAY);
    }
    g_internal_led.show();
    if (g_neopixel_mutex != 0) {
        xSemaphoreGive(g_neopixel_mutex);
    }
}

// ---- Telemetría serial (@STATE JSON por línea) ----

#ifndef TELEMETRY_TASK_STACK_BYTES
#define TELEMETRY_TASK_STACK_BYTES 8192
#endif

#ifndef TELEMETRY_TASK_PRIORITY
#define TELEMETRY_TASK_PRIORITY 1
#endif

#ifndef TELEMETRY_TASK_CORE
#define TELEMETRY_TASK_CORE 1
#endif

#ifndef TELEMETRY_PERIOD_MS
#define TELEMETRY_PERIOD_MS 50
#endif

#ifndef TELEMETRY_KEEPALIVE_MS
#define TELEMETRY_KEEPALIVE_MS 1000
#endif

static TaskHandle_t g_telemetry_task = 0;
static SemaphoreHandle_t g_serial_mutex = 0;
static volatile int g_intr_active_platform = 0;
static volatile uint32_t g_state_seq = 0;
static volatile int g_telemetry_active = 0;

// Canal direction bridge (set by OS; read by platform tasks)
static volatile int g_platform_canal_direction = -1;

extern "C" void platform_set_canal_direction(int direction) {
    g_platform_canal_direction = direction;
}

extern "C" int platform_get_canal_direction(void) {
    return g_platform_canal_direction;
}

static void serial_mutex_init_once(void) {
    if (g_serial_mutex == 0) {
        g_serial_mutex = xSemaphoreCreateMutex();
    }
}

static int serial_try_lock(TickType_t ticks_to_wait) {
    if (g_serial_mutex == 0) {
        // If mutex isn't available, don't block. Caller may print unlocked.
        return 0;
    }
    return (xSemaphoreTake(g_serial_mutex, ticks_to_wait) == pdTRUE) ? 1 : 0;
}

static void serial_unlock(void) {
    if (g_serial_mutex != 0) {
        (void)xSemaphoreGive(g_serial_mutex);
    }
}

static int buf_append(char* buf, size_t cap, size_t* len, const char* fmt, ...) {
    if (buf == 0 || cap == 0 || len == 0 || fmt == 0) return -1;
    if (*len >= cap) return -1;

    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf + *len, cap - *len, fmt, ap);
    va_end(ap);

    if (n < 0) return -1;
    if ((size_t)n >= (cap - *len)) {
        // Truncated.
        *len = cap - 1;
        buf[*len] = '\0';
        return -1;
    }

    *len += (size_t)n;
    return 0;
}

static int leds_snapshot_equal(
    const leds_cola_snapshot_t* a,
    const leds_cola_snapshot_t* b
) {
    if (a == 0 || b == 0) return 0;
    for (int i = 0; i < LEDS_COLA_MAX_POS; i++) {
        if (a->pwm[i] != b->pwm[i]) return 0;
    }
    return 1;
}

static int oled_ship_equal(
    const oled_ship_snapshot_t* a,
    const oled_ship_snapshot_t* b
) {
    if (a == 0 || b == 0) return 0;
    return (a->id == b->id) &&
        (a->direction == b->direction) &&
        (a->priority == b->priority) &&
        (a->speed == b->speed) &&
        (a->canal_pos == b->canal_pos);
}

static int oled_list_equal(
    const oled_canal_snapshot_list_t* a,
    const oled_canal_snapshot_list_t* b
) {
    if (a == 0 || b == 0) return 0;
    if (a->count != b->count) return 0;
    int n = a->count;
    if (n < 0) n = 0;
    if (n > OLED_CANAL_MAX_SHIPS) n = OLED_CANAL_MAX_SHIPS;
    for (int i = 0; i < n; i++) {
        if (!oled_ship_equal(&a->ships[i], &b->ships[i])) return 0;
    }
    return 1;
}

static size_t serial_write_nonblocking(const uint8_t* data, size_t nbytes) {
    if (data == 0 || nbytes == 0) {
        return 0;
    }

    const int aw = Serial.availableForWrite();
    if (aw <= 0) {
        return 0;
    }

    size_t to_write = nbytes;
    if (to_write > (size_t)aw) {
        to_write = (size_t)aw;
    }

    return Serial.write(data, to_write);
}

static void telemetry_task(void* arg) {
    (void)arg;

    leds_cola_snapshot_t last_left;
    leds_cola_snapshot_t last_right;
    oled_canal_snapshot_list_t last_list;
    int last_canal_len = -1;
    int last_intr = -1;
    int last_can_dir = 0x7fffffff;
    uint32_t last_emit_ms = 0;

    char pending[2048];
    size_t pending_len = 0;
    size_t pending_off = 0;

    leds_cola_snapshot_t queued_left;
    leds_cola_snapshot_t queued_right;
    oled_canal_snapshot_list_t queued_list;
    int queued_canal_len = 0;
    int queued_intr = 0;
    int queued_can_dir = -1;
    uint32_t queued_emit_ms = 0;

    for (int i = 0; i < LEDS_COLA_MAX_POS; i++) {
        last_left.pwm[i] = -1;
        last_right.pwm[i] = -1;
    }
    last_list.count = -1;

    // Let the rest of the system boot.
    vTaskDelay(pdMS_TO_TICKS(200));

    for (;;) {
        // Wake either periodically or when intrusión cambia.
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(TELEMETRY_PERIOD_MS));

        // Update internal LED based on current canal direction.
        internal_led_update_if_needed();

        // If we have pending bytes, flush them first.
        if (pending_len > 0) {
            while (pending_off < pending_len) {
                const size_t wrote = serial_write_nonblocking(
                    (const uint8_t*)(pending + pending_off),
                    pending_len - pending_off
                );
                if (wrote == 0) {
                    break;
                }
                pending_off += wrote;
            }

            if (pending_off < pending_len) {
                // Still pending; don't generate new states yet.
                continue;
            }

            // Fully sent.
            pending_len = 0;
            pending_off = 0;

            last_left = queued_left;
            last_right = queued_right;
            last_list = queued_list;
            last_canal_len = queued_canal_len;
            last_intr = queued_intr;
            last_can_dir = queued_can_dir;
            last_emit_ms = queued_emit_ms;
        }

        leds_cola_snapshot_t left;
        leds_cola_snapshot_t right;
        oled_canal_snapshot_list_t list;
        int canal_len = 0;

        (void)memset(&left, 0, sizeof(left));
        (void)memset(&right, 0, sizeof(right));
        (void)memset(&list, 0, sizeof(list));

        if (leds_cola_get_snapshots(&left, &right) != 0) {
            continue;
        }

        if (oled_canal_get_last_snapshot_list(&canal_len, &list) != 0) {
            // OLED puede no estar activa aún; igual enviamos LEDs + intrusión.
            canal_len = 0;
            list.count = 0;
        }

        const int intr = g_intr_active_platform ? 1 : 0;
        const int can_dir = platform_get_canal_direction();
        const uint32_t now_ms = (uint32_t)millis();

        const int changed =
            (!leds_snapshot_equal(&left, &last_left)) ||
            (!leds_snapshot_equal(&right, &last_right)) ||
            (canal_len != last_canal_len) ||
            (!oled_list_equal(&list, &last_list)) ||
            (intr != last_intr) ||
            (can_dir != last_can_dir);

        const int keepalive =
            (last_emit_ms == 0) ||
            ((uint32_t)(now_ms - last_emit_ms) >= (uint32_t)TELEMETRY_KEEPALIVE_MS);

        if (!changed && !keepalive) {
            continue;
        }

        // Prepare a new line in 'pending'.
        size_t len = 0;
        pending[0] = '\0';

        const uint32_t seq = ++g_state_seq;

        (void)buf_append(
            pending,
            sizeof(pending),
            &len,
            "@STATE {\"seq\":%lu,\"t\":%lu,\"intr\":%d,\"canDir\":%d,",
            (unsigned long)seq,
            (unsigned long)now_ms,
            intr,
            can_dir
        );

        (void)buf_append(
            pending,
            sizeof(pending),
            &len,
            "\"ledL\":[%d,%d,%d,%d],\"ledR\":[%d,%d,%d,%d],",
            left.pwm[0], left.pwm[1], left.pwm[2], left.pwm[3],
            right.pwm[0], right.pwm[1], right.pwm[2], right.pwm[3]
        );

        int ship_count = list.count;
        if (ship_count < 0) ship_count = 0;
        if (ship_count > OLED_CANAL_MAX_SHIPS) ship_count = OLED_CANAL_MAX_SHIPS;

        (void)buf_append(
            pending,
            sizeof(pending),
            &len,
            "\"canLen\":%d,\"ships\":[",
            canal_len
        );

        for (int i = 0; i < ship_count; i++) {
            const oled_ship_snapshot_t* s = &list.ships[i];

            (void)buf_append(
                pending,
                sizeof(pending),
                &len,
                "%s{\"id\":%d,\"dir\":%d,\"pr\":%d,\"spd\":%d,\"pos\":%d}",
                (i == 0) ? "" : ",",
                s->id,
                s->direction,
                s->priority,
                s->speed,
                s->canal_pos
            );
        }

        (void)buf_append(pending, sizeof(pending), &len, "]}\n");

        pending_len = len;
        pending_off = 0;

        queued_left = left;
        queued_right = right;
        queued_list = list;
        queued_canal_len = canal_len;
        queued_intr = intr;
        queued_can_dir = can_dir;
        queued_emit_ms = now_ms;
    }
}

static void telemetry_start_once(void) {
    static int started = 0;
    if (started) return;
    started = 1;

    // Mutex init: logs and telemetry share Serial.
    serial_mutex_init_once();

    // Ensure internal LED is on as early as possible.
    internal_led_update_if_needed();

    xTaskCreatePinnedToCore(
        telemetry_task,
        "telemetry",
        TELEMETRY_TASK_STACK_BYTES,
        0,
        TELEMETRY_TASK_PRIORITY,
        &g_telemetry_task,
        TELEMETRY_TASK_CORE
    );

    g_telemetry_active = 1;
}

extern "C" void platform_log(const char* msg) {
    if (msg == 0) {
        return;
    }

    // Avoid corrupting @STATE lines: when telemetry is active, silence logs.
    if (g_telemetry_active) {
        return;
    }

    // Best-effort logging: don't ever block the system waiting for Serial.
    const int locked = serial_try_lock(0);
    if (locked || g_serial_mutex == 0) {
        Serial.println(msg);
        if (locked) {
            serial_unlock();
        }
    }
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

    // Start telemetry only after init is fully complete.
    telemetry_start_once();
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

    // Start telemetry only after init is fully complete.
    telemetry_start_once();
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

#if defined(APP_CONFIG_SOURCE_LITTLEFS)
static int platform_read_embedded_app_config(char* out, int out_len) {
    if (out == 0 || out_len <= 1) return -1;

    const size_t embedded_len =
        (size_t)(app_config_ini_end - app_config_ini_start);
    if (embedded_len == 0) return -1;

    size_t copy_len = embedded_len;
    if (copy_len > (size_t)(out_len - 1)) {
        copy_len = (size_t)(out_len - 1);
    }

    memcpy(out, app_config_ini_start, copy_len);
    out[copy_len] = '\0';
    return (int)copy_len;
}

static int platform_is_app_config_path(const char* path) {
    if (path == 0) return 0;
    return (strcmp(path, "/app_config.ini") == 0) ||
           (strcmp(path, "app_config.ini") == 0) ||
           (strcmp(path, "/data/app_config.ini") == 0) ||
           (strcmp(path, "data/app_config.ini") == 0);
}
#endif

extern "C" void platform_filesystem_init(void) {
#if defined(APP_CONFIG_SOURCE_LITTLEFS)
    if (g_littlefs_mounted) return;

    if (LittleFS.begin(false)) {
        g_littlefs_mounted = 1;
        platform_log("CFG: LittleFS montado");
        return;
    }

    platform_log("CFG: LittleFS no disponible (se usará INI embebido si aplica)");
#endif
}

extern "C" int platform_read_text_file(const char* path, char* out, int out_len) {
    if (path == 0 || out == 0 || out_len <= 1) return -1;

#if defined(APP_CONFIG_SOURCE_LITTLEFS)
    if (!g_littlefs_mounted) {
        platform_filesystem_init();
    }

    if (g_littlefs_mounted) {
        File f = LittleFS.open(path, "r");
        if (f) {
            int total = 0;
            while (f.available() && total < (out_len - 1)) {
                int c = f.read();
                if (c < 0) break;
                out[total++] = (char)c;
            }
            out[total] = '\0';
            f.close();
            if (total > 0) {
                if (platform_is_app_config_path(path)) {
                    platform_log("CFG: leído desde LittleFS");
                }
                return total;
            }
        }
    }

    if (platform_is_app_config_path(path)) {
        int n = platform_read_embedded_app_config(out, out_len);
        if (n > 0) {
            platform_log("CFG: leído desde flash embebida (fallback)");
            return n;
        }
    }

    return -1;
#else
    (void)path;
    (void)out;
    (void)out_len;
    return -1;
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
            g_intr_active_platform = intrusion_active ? 1 : 0;
            app_on_ultrasonic_intrusion_changed(intrusion_active ? 1 : 0);

            // Low-latency: push an immediate telemetry update.
            if (g_telemetry_task != 0) {
                xTaskNotifyGive(g_telemetry_task);
            }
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