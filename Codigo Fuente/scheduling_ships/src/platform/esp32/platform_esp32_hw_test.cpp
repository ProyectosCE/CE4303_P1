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

static void hw_test_set_all_leds(int value) {
    const int total = LEDS_COLA_NEOPIXEL_COUNT * 2;

    for (int i = 0; i < total; i++) {
        platform_leds_set(i, value);
    }
}

static void hw_test_set_single_led(int index, int value) {
    const int total = LEDS_COLA_NEOPIXEL_COUNT * 2;

    /*
     * Importante:
     * No usamos solo platform_leds_set(index, value), porque la implementación
     * física puede hacer show() solo al final de cada tira.
     *
     * Entonces refrescamos el frame completo en cada paso.
     */
    for (int i = 0; i < total; i++) {
        platform_leds_set(i, (i == index) ? value : 0);
    }
}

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