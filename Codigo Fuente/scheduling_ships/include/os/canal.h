#ifndef OS_CANAL_H
#define OS_CANAL_H

#include "os/ship.h"

typedef enum {
    CANAL_MOVE_NO_ACTION = 0,
    CANAL_MOVE_MOVED,
    CANAL_MOVE_BLOCKED,
    CANAL_MOVE_EXITED,
    CANAL_MOVE_DONE,
    CANAL_MOVE_ERROR
} canal_move_result_t;

typedef struct {
    ship_t* occupied_by;
} canal_position_t;

typedef struct {
    canal_position_t* positions;
    int position_count;

    ship_t** active_ships;
    int max_active_ships;
    int active_count;

    ship_direction_t active_direction;
} canal_t;

int canal_init(
    canal_t* canal,
    int position_count,
    int max_active_ships
);

void canal_destroy(canal_t* canal);

int canal_is_empty(const canal_t* canal);
int canal_is_full(const canal_t* canal);

int canal_is_valid_position(
    const canal_t* canal,
    int position
);

int canal_is_position_free(
    const canal_t* canal,
    int position
);

int canal_get_entry_position(
    const canal_t* canal,
    ship_direction_t direction
);

int canal_can_admit(
    const canal_t* canal,
    const ship_t* ship
);

int canal_admit_ship(
    canal_t* canal,
    ship_t* ship,
    int current_tick
);

int canal_remove_ship(
    canal_t* canal,
    ship_t* ship
);

int canal_finish_ship(
    canal_t* canal,
    ship_t* ship,
    int current_tick
);

int canal_preempt_ship(
    canal_t* canal,
    ship_t* ship
);

canal_move_result_t canal_try_move_ship_one_position(
    canal_t* canal,
    ship_t* ship,
    int current_tick
);

void canal_wake_blocked_ships_waiting_for_position(
    canal_t* canal,
    int released_position
);

void canal_update_active_direction_if_empty(canal_t* canal);

#endif