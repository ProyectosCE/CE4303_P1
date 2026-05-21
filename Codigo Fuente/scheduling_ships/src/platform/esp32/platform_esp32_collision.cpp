/**
 * @file platform_esp32_collision.cpp
 * @brief Implementación de la señalización de colisiones fatales en ESP32.
 */

#include <Arduino.h>

extern "C" {
    #include "../interface.h"
}

/**
 * @brief Señaliza una colisión fatal y detiene el sistema en un bucle seguro.
 *
 * La función publica el error por log, actualiza los indicadores visuales y
 * luego permanece en un bucle infinito reforzando la señal de colisión para que
 * el estado de fallo sea claramente visible en la plataforma.
 *
 * @param ship_a_id Identificador del primer barco involucrado.
 * @param ship_b_id Identificador del segundo barco involucrado.
 * @param position Posición donde ocurrió la colisión.
 */
extern "C" void platform_signal_collision_error(
    int ship_a_id,
    int ship_b_id,
    int position
) {
    char msg[128];

    snprintf(
        msg,
        sizeof(msg),
        "COLLISION_FATAL: ship_a=%d ship_b=%d position=%d",
        ship_a_id,
        ship_b_id,
        position
    );

    platform_log(msg);

    platform_leds_signal_collision_error();
    platform_oled_show_collision_error();

    /*
     * Falla fatal:
     * no se recupera ni se reencola.
     * El sistema queda detenido mostrando el error.
     */
    for (;;) {
        // Se refuerza continuamente la señal para mantener visible el fallo.
        platform_leds_signal_collision_error();
        platform_oled_show_collision_error();
        platform_delay_ms(1000);
    }
}