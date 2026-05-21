/**
 * @file platform_esp32_hw_test.cpp
 * @brief Rutinas de prueba de hardware para verificar tiras de LEDs y OLED.
 */

#include <Arduino.h>

extern "C" {
    #include "../interface.h"
}

#ifndef LEDS_COLA_NEOPIXEL_COUNT
#define LEDS_COLA_NEOPIXEL_COUNT 4
#endif

#ifndef HW_INIT_TEST_STEP_MS
#define HW_INIT_TEST_STEP_MS 250
#endif

#ifndef HW_INIT_TEST_ALL_MS
#define HW_INIT_TEST_ALL_MS 600
#endif

/*
 * Valores interpretados por platform_leds_set():
 *   0 = apagado
 *   1 = verde
 *   2 = amarillo
 *   3 = rojo
 *   4+ = blanco
 */
#ifndef HW_INIT_TEST_RIGHT_CODE
#define HW_INIT_TEST_RIGHT_CODE 1
#endif

#ifndef HW_INIT_TEST_LEFT_CODE
#define HW_INIT_TEST_LEFT_CODE 2
#endif

#ifndef HW_INIT_TEST_ALL_CODE
#define HW_INIT_TEST_ALL_CODE 4
#endif

/**
 * @brief Establece un mismo valor en todas las posiciones de ambas tiras.
 *
 * @param value Valor de prioridad/estado a aplicar en cada LED.
 */
static void hw_test_set_all_leds(int value) {
    const int total = LEDS_COLA_NEOPIXEL_COUNT * 2;

    for (int i = 0; i < total; i++) {
        platform_leds_set(i, value);
    }
}

/**
 * @brief Enciende únicamente un LED (refrescando todo el frame por compatibilidad).
 *
 * Importante: algunas implementaciones físicas actualizan la tira entera solo
 * después de llamar a show(), por lo que se refresca todo el frame en cada paso.
 *
 * @param index Índice del LED a activar.
 * @param value Valor de prioridad/estado a aplicar en el LED.
 */
static void hw_test_set_single_led(int index, int value) {
    const int total = LEDS_COLA_NEOPIXEL_COUNT * 2;

    for (int i = 0; i < total; i++) {
        platform_leds_set(i, (i == index) ? value : 0);
    }
}

/**
 * @brief Ejecuta la secuencia completa de pruebas de salida de LEDs y OLED.
 *
 * La función muestra mensajes por serial, despliega un mensaje inicial en el OLED,
 * prueba cada LED de la tira derecha e izquierda, y finalmente enciende ambas
 * tiras por un tiempo para verificar estado "todo encendido".
 */
extern "C" void platform_test_hw_init_output(void) {
    platform_log("HW_TEST: starting LED strip output test");

    platform_oled_show_boot_message(
        "Iniciando sistema",
        "Scheduler Ship",
        "Operativos TEC IS2026"
    );

    platform_leds_init();

    hw_test_set_all_leds(0);
    platform_delay_ms(5);

    /*
     * RIGHT strip:
     * index 0..3
     */
    platform_log("HW_TEST: testing RIGHT LED strip");

    for (int i = 0; i < LEDS_COLA_NEOPIXEL_COUNT; i++) {
        hw_test_set_single_led(i, HW_INIT_TEST_RIGHT_CODE);
        platform_delay_ms(HW_INIT_TEST_STEP_MS);
    }

    hw_test_set_all_leds(0);
    platform_delay_ms(5);

    /*
     * LEFT strip:
     * index 4..7 si LEDS_COLA_NEOPIXEL_COUNT = 4
     */
    platform_log("HW_TEST: testing LEFT LED strip");

    for (int i = 0; i < LEDS_COLA_NEOPIXEL_COUNT; i++) {
        int index = LEDS_COLA_NEOPIXEL_COUNT + i;

        hw_test_set_single_led(index, HW_INIT_TEST_LEFT_CODE);
        platform_delay_ms(HW_INIT_TEST_STEP_MS);
    }

    hw_test_set_all_leds(0);
    platform_delay_ms(5);

    /*
     * Ambas tiras completas.
     */
    platform_log("HW_TEST: testing both strips full ON");

    hw_test_set_all_leds(HW_INIT_TEST_ALL_CODE);
    platform_delay_ms(HW_INIT_TEST_ALL_MS);

    hw_test_set_all_leds(0);
    platform_delay_ms(5);

    platform_log("HW_TEST: LED strip output test finished");
}