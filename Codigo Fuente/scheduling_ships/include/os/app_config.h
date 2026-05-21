#ifndef OS_APP_CONFIG_H
#define OS_APP_CONFIG_H

#include "os/ship.h"
#include "os/flow_control.h"
#include "os/scheduler/scheduler_types.h"

typedef struct {
    int tick_duration_ms;
    int random_seed;
} simulation_config_t;

typedef struct {
    int position_count;
    int max_active_ships;

    /*
     * Velocidad base del canal.
     * Cada barco usa:
     *   effective_speed = canal.speed * ship.speed_multiplier
     */
    int speed;

    /*
     * EDF / tiempo real:
     * Tiempo máximo permitido para cruzar el canal.
     *
     * Es deadline relativo global:
     *   ship.deadline_ticks = canal.max_crossing_time_ticks
     *   ship.abs_deadline = ship.arrival_time_ticks + ship.deadline_ticks
     */
    int max_crossing_time_ticks;
} canal_config_t;

typedef struct {
    scheduler_kind_t type;
    int rr_quantum_ticks;
} scheduler_config_t;

typedef struct {
    flow_policy_t policy;
    int equidad_w;
    int letrero_time_ticks;
    ship_direction_t initial_direction;
} flow_control_config_t;

typedef struct {
    simulation_config_t simulation;
    canal_config_t canal;
    scheduler_config_t scheduler;
    flow_control_config_t flow_control;

    ship_spec_t* ships;
    int ship_count;
} app_config_t;

void app_config_init_defaults(app_config_t* config);
void app_config_destroy(app_config_t* config);
int app_config_validate(const app_config_t* config);

#endif