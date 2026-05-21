#ifndef OS_SHIP_H
#define OS_SHIP_H

#include "ul_thread.h"

#define SHIP_INVALID_POSITION (-1)


typedef enum {
    SHIP_DIRECTION_LTR = -1,
    SHIP_DIRECTION_NONE = 0,
    SHIP_DIRECTION_RTL = 1
} ship_direction_t;

typedef enum {
    SHIP_NOT_ARRIVED = 0,
    SHIP_READY,
    SHIP_IN_CANAL,
    SHIP_BLOCKED_BY_POSITION,
    SHIP_PREEMPTED,
    SHIP_DONE
} ship_state_t;

typedef struct {
    ship_direction_t direction;

    int priority;

    /*
     * Multiplicador asignado al crear el barco.
     * Se escoge pseudoaleatoriamente según priority.
     */
    int speed_multiplier;

    /*
     * Velocidad efectiva:
     *   speed = canal.speed * speed_multiplier
     */
    int speed;

    int arrival_time_ticks;
    int deadline_ticks;
    int wcet_ticks;
    int period_ticks;
} ship_spec_t;

typedef struct ship {
    int id;

    ship_spec_t spec;
    ul_thread_t thread;

    ship_state_t state;

    int position_index;
    int waiting_for_position;
    int saved_position_index;

    int moves_budget;
    int preempt_requested;

    int entered_tick;
    int finished_tick;

    int movements_done;
    int blocked_ticks;
    int waiting_ticks;
} ship_t;

/* FUNCIONES */

int ship_spec_validate(const ship_spec_t* spec);

int ship_init_from_spec(
    ship_t* ship,
    const ship_spec_t* spec,
    int generated_id
);

void ship_reset_runtime_state(ship_t* ship);

int ship_is_done(const ship_t* ship);
int ship_is_ready(const ship_t* ship);
int ship_is_inside_canal(const ship_t* ship);
int ship_is_blocked(const ship_t* ship);

int ship_direction_delta(ship_direction_t direction);

int ship_direction_is_ltr(ship_direction_t direction);
int ship_direction_is_rtl(ship_direction_t direction);

int ship_entry_position(
    ship_direction_t direction,
    int canal_position_count
);

int ship_next_position(const ship_t* ship);

int ship_position_is_outside(
    ship_direction_t direction,
    int position,
    int canal_position_count
);

void ship_prepare_for_tick(ship_t* ship);

void ship_mark_ready(ship_t* ship);
void ship_mark_in_canal(ship_t* ship);
void ship_mark_blocked(ship_t* ship, int waiting_for_position);
void ship_mark_preempted(ship_t* ship);
void ship_mark_done(ship_t* ship, int current_tick);

void ship_set_position(ship_t* ship, int position);
void ship_clear_position(ship_t* ship);

void ship_register_successful_move(ship_t* ship);

const char* ship_direction_to_string(ship_direction_t direction);
const char* ship_state_to_string(ship_state_t state);

#endif