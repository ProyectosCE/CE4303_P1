/**
 * @file platform_esp32_leds_strips.cpp
 * @brief Implementación de control para tiras de LEDs Neopixel en ESP32.
 *
 * Provee inicialización, ajuste individual de LEDs, escritura en bloque de
 * prioridades y señalización de errores de colisión en las tiras.
 */

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

extern "C" {
    #include "../interface.h"
}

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
#define LEDS_COLA_NEOPIXEL_INTENSITY 32
#endif

/**
 * @brief Indicador de que las tiras LED ya fueron inicializadas.
 */
static int g_led_strips_initialized = 0;

/**
 * @brief Mutex que protege acceso concurrente a las tiras LED.
 */
static SemaphoreHandle_t g_led_strips_mutex = 0;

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

/**
 * @brief Traduce una prioridad numérica a un color RGB adecuado para la tira.
 *
 * - 0 => apagado
 * - 1 => verde
 * - 2 => naranja
 * - 3 => morado
 * - >=4 => blanco (debug)
 *
 * @param strip Referencia a la tira (para usar la API Color).
 * @param priority Prioridad a mapear.
 * @return uint32_t Color codificado según la API de Adafruit_NeoPixel.
 */
static uint32_t led_strip_color_for_priority(
    Adafruit_NeoPixel& strip,
    int priority
) {
    const int v = LEDS_COLA_NEOPIXEL_INTENSITY;

    if (priority <= 0) {
        return strip.Color(0, 0, 0);
    }

    if (priority == 1) {
        return strip.Color(0, v, 0);          // verde
    }

    if (priority == 2) {
        return strip.Color(v, v / 2, 0);      // naranja
    }

    if (priority == 3) {
        return strip.Color(v, 0, v);          // morado
    }

    return strip.Color(v, v, v);              // blanco debug
}

/**
 * @brief Inicializa las tiras LED y el mutex de protección.
 *
 * Esta función es idempotente: si ya se inicializó, retorna sin hacer nada.
 */
extern "C" void platform_leds_init(void) {
    if (g_led_strips_initialized) {
        return;
    }

    if (g_led_strips_mutex == 0) {
        g_led_strips_mutex = xSemaphoreCreateMutex();
    }

    g_leds_right.begin();
    g_leds_left.begin();

    g_leds_right.clear();
    g_leds_left.clear();

    g_leds_right.show();
    g_leds_left.show();

    g_led_strips_initialized = 1;

    platform_log("LED_STRIPS: initialized");
}

/**
 * @brief Establece el valor de un LED individual identificado por índice global.
 *
 * El índice 0..(N-1) corresponde a la tira derecha; N..(2N-1) a la izquierda.
 * La función toma y libera el mutex para proteger operaciones concurrentes.
 *
 * @param index Índice global del LED en ambas tiras.
 * @param duty_0_255 Valor interpretado como prioridad/estado.
 */
extern "C" void platform_leds_set(
    int index,
    int duty_0_255
) {
    if (!g_led_strips_initialized) {
        platform_leds_init();
    }

    const int total = LEDS_COLA_NEOPIXEL_COUNT * 2;

    if (index < 0 || index >= total) {
        return;
    }

    int priority = duty_0_255;

    if (priority < 0) {
        priority = 0;
    }

    if (g_led_strips_mutex != 0) {
        xSemaphoreTake(g_led_strips_mutex, portMAX_DELAY);
    }

    if (index < LEDS_COLA_NEOPIXEL_COUNT) {
        int pixel = index;

        g_leds_right.setPixelColor(
            pixel,
            led_strip_color_for_priority(g_leds_right, priority)
        );

        if (pixel == LEDS_COLA_NEOPIXEL_COUNT - 1) {
            g_leds_right.show();
        }
    } else {
        int pixel = index - LEDS_COLA_NEOPIXEL_COUNT;

        g_leds_left.setPixelColor(
            pixel,
            led_strip_color_for_priority(g_leds_left, priority)
        );

        if (pixel == LEDS_COLA_NEOPIXEL_COUNT - 1) {
            g_leds_left.show();
        }
    }

    if (g_led_strips_mutex != 0) {
        xSemaphoreGive(g_led_strips_mutex);
    }
}

/**
 * @brief Escribe en bloque las prioridades de las colas hacia ambas tiras.
 *
 * @param right_values Arreglo con prioridades para la tira derecha.
 * @param left_values Arreglo con prioridades para la tira izquierda.
 * @param count Número de posiciones válidas en los arreglos (recortado a N).
 */
extern "C" void platform_leds_write_queues(
    const int* right_values,
    const int* left_values,
    int count
) {
    if (right_values == 0 || left_values == 0) {
        return;
    }

    if (!g_led_strips_initialized) {
        platform_leds_init();
    }

    if (count < 0) {
        count = 0;
    }

    if (count > LEDS_COLA_NEOPIXEL_COUNT) {
        count = LEDS_COLA_NEOPIXEL_COUNT;
    }

    if (g_led_strips_mutex != 0) {
        xSemaphoreTake(g_led_strips_mutex, portMAX_DELAY);
    }

    for (int i = 0; i < LEDS_COLA_NEOPIXEL_COUNT; i++) {
        int right_priority = right_values[i];
        int left_priority = left_values[i];

        g_leds_right.setPixelColor(
            i,
            led_strip_color_for_priority(g_leds_right, right_priority)
        );

        g_leds_left.setPixelColor(
            i,
            led_strip_color_for_priority(g_leds_left, left_priority)
        );
    }

    g_leds_right.show();
    g_leds_left.show();

    if (g_led_strips_mutex != 0) {
        xSemaphoreGive(g_led_strips_mutex);
    }
}


/**
 * @brief Señaliza una colisión en ambas tiras poniendo todos los LEDs a rojo.
 *
 * Protege la operación con el mutex y asegura que el estado quede visible.
 */
extern "C" void platform_leds_signal_collision_error(void) {
    if (!g_led_strips_initialized) {
        platform_leds_init();
    }

    const int v = LEDS_COLA_NEOPIXEL_INTENSITY;

    if (g_led_strips_mutex != 0) {
        xSemaphoreTake(g_led_strips_mutex, portMAX_DELAY);
    }

    for (int i = 0; i < LEDS_COLA_NEOPIXEL_COUNT; i++) {
        g_leds_right.setPixelColor(
            i,
            g_leds_right.Color(v, 0, 0)
        );

        g_leds_left.setPixelColor(
            i,
            g_leds_left.Color(v, 0, 0)
        );
    }

    g_leds_right.show();
    g_leds_left.show();

    if (g_led_strips_mutex != 0) {
        xSemaphoreGive(g_led_strips_mutex);
    }
}