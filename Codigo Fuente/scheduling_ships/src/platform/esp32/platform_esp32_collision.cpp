#include <Arduino.h>

extern "C" {
    #include "../interface.h"
}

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
        platform_leds_signal_collision_error();
        platform_oled_show_collision_error();
        platform_delay_ms(1000);
    }
}