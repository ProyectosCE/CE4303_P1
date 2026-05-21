#ifndef IO_SNAPSHOT_H
#define IO_SNAPSHOT_H

#include "os/ship.h"

#ifndef LEDS_COLA_MAX_POS
#define LEDS_COLA_MAX_POS 4
#endif

typedef struct {
    int ready_left_count;
    int ready_right_count;

    /*
     * Primeros 4 barcos desde la cabeza de cada cola.
     * Valor 0 significa LED apagado.
     * Valor 1,2,3 corresponde a prioridad/color.
     */
    int left_priorities[LEDS_COLA_MAX_POS];
    int right_priorities[LEDS_COLA_MAX_POS];

    int active_count;
    int blocked_count;
    int completed_count;
    int total_ships;

    ship_direction_t active_direction;
} cola_leds_snapshot_t;

typedef struct {
    int current_tick;

    const char* scheduler_name;
    const char* flow_policy_name;

    ship_direction_t active_direction;

    int active_count;
    int max_active_ships;

    int position_count;

    int ready_left_count;
    int ready_right_count;

    int completed_count;
    int total_ships;
} canal_oled_snapshot_t;

typedef struct {
    cola_leds_snapshot_t cola_leds;
    canal_oled_snapshot_t canal_oled;
} io_snapshot_t;

#endif