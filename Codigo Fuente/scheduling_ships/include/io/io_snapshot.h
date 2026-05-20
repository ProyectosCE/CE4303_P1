#ifndef IO_SNAPSHOT_H
#define IO_SNAPSHOT_H

#include "os/ship.h"

typedef struct {
    int ready_left_count;
    int ready_right_count;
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