#include "os/canal.h"

#include <stdlib.h>

static int canal_find_active_ship_index(
    const canal_t* canal,
    const ship_t* ship
) {
    if (canal == 0 || ship == 0) return -1;

    for (int i = 0; i < canal->max_active_ships; i++) {
        if (canal->active_ships[i] == ship) {
            return i;
        }
    }

    return -1;
}

static int canal_add_active_ship(
    canal_t* canal,
    ship_t* ship
) {
    if (canal == 0 || ship == 0) return 0;
    if (canal_is_full(canal)) return 0;

    if (canal_find_active_ship_index(canal, ship) >= 0) {
        return 1;
    }

    for (int i = 0; i < canal->max_active_ships; i++) {
        if (canal->active_ships[i] == 0) {
            canal->active_ships[i] = ship;
            canal->active_count++;
            return 1;
        }
    }

    return 0;
}

static int canal_get_admission_position(
    const canal_t* canal,
    const ship_t* ship
) {
    if (canal == 0 || ship == 0) return SHIP_INVALID_POSITION;

    if (
        ship->saved_position_index >= 0 &&
        ship->saved_position_index < canal->position_count
    ) {
        return ship->saved_position_index;
    }

    return ship_entry_position(ship->spec.direction, canal->position_count);
}

static int canal_remove_active_ship(
    canal_t* canal,
    ship_t* ship
) {
    if (canal == 0 || ship == 0) return 0;

    int index = canal_find_active_ship_index(canal, ship);

    if (index < 0) {
        return 0;
    }

    canal->active_ships[index] = 0;

    if (canal->active_count > 0) {
        canal->active_count--;
    }

    return 1;
}

int canal_init(
    canal_t* canal,
    int position_count,
    int max_active_ships
) {
    if (canal == 0) return 0;
    if (position_count <= 0) return 0;
    if (max_active_ships <= 0) return 0;
    if (max_active_ships > position_count) return 0;

    canal->positions = 0;
    canal->active_ships = 0;

    canal->position_count = position_count;
    canal->max_active_ships = max_active_ships;
    canal->active_count = 0;
    canal->active_direction = SHIP_DIRECTION_NONE;

    canal->positions = (canal_position_t*)calloc(
        (size_t)position_count,
        sizeof(canal_position_t)
    );

    if (canal->positions == 0) {
        canal_destroy(canal);
        return 0;
    }

    canal->active_ships = (ship_t**)calloc(
        (size_t)max_active_ships,
        sizeof(ship_t*)
    );

    if (canal->active_ships == 0) {
        canal_destroy(canal);
        return 0;
    }

    return 1;
}

void canal_destroy(canal_t* canal) {
    if (canal == 0) return;

    if (canal->positions != 0) {
        free(canal->positions);
    }

    if (canal->active_ships != 0) {
        free(canal->active_ships);
    }

    canal->positions = 0;
    canal->active_ships = 0;

    canal->position_count = 0;
    canal->max_active_ships = 0;
    canal->active_count = 0;
    canal->active_direction = SHIP_DIRECTION_NONE;
}

int canal_is_empty(const canal_t* canal) {
    return canal == 0 || canal->active_count == 0;
}

int canal_is_full(const canal_t* canal) {
    if (canal == 0) return 1;

    return canal->active_count >= canal->max_active_ships;
}

int canal_is_valid_position(
    const canal_t* canal,
    int position
) {
    if (canal == 0) return 0;

    return position >= 0 && position < canal->position_count;
}

int canal_is_position_free(
    const canal_t* canal,
    int position
) {
    if (!canal_is_valid_position(canal, position)) {
        return 0;
    }

    return canal->positions[position].occupied_by == 0;
}

int canal_get_entry_position(
    const canal_t* canal,
    ship_direction_t direction
) {
    if (canal == 0) return SHIP_INVALID_POSITION;

    return ship_entry_position(direction, canal->position_count);
}

int canal_can_admit(
    const canal_t* canal,
    const ship_t* ship
) {
    if (canal == 0 || ship == 0) return 0;
    if (canal_is_full(canal)) return 0;

    if (
        canal->active_direction != SHIP_DIRECTION_NONE &&
        canal->active_direction != ship->spec.direction
    ) {
        return 0;
    }

    int target_position = canal_get_admission_position(
        canal,
        ship
    );

    if (!canal_is_valid_position(canal, target_position)) {
        return 0;
    }

    if (!canal_is_position_free(canal, target_position)) {
        return 0;
    }

    return 1;
}

int canal_admit_ship(
    canal_t* canal,
    ship_t* ship,
    int current_tick
) {
    if (canal == 0 || ship == 0) return 0;
    if (!canal_can_admit(canal, ship)) return 0;

    int target_position = canal_get_admission_position(
        canal,
        ship
    );

    canal->positions[target_position].occupied_by = ship;
    ship_set_position(ship, target_position);

    if (!canal_add_active_ship(canal, ship)) {
        canal->positions[target_position].occupied_by = 0;
        ship_clear_position(ship);
        return 0;
    }

    if (canal->active_direction == SHIP_DIRECTION_NONE) {
        canal->active_direction = ship->spec.direction;
    }

    if (ship->entered_tick < 0) {
        ship->entered_tick = current_tick;
    }

    ship_mark_in_canal(ship);

    return 1;
}

int canal_remove_ship(
    canal_t* canal,
    ship_t* ship
) {
    if (canal == 0 || ship == 0) return 0;

    int old_position = ship->position_index;

    if (
        canal_is_valid_position(canal, old_position) &&
        canal->positions[old_position].occupied_by == ship
    ) {
        canal->positions[old_position].occupied_by = 0;
    }

    canal_remove_active_ship(canal, ship);

    ship_clear_position(ship);
    ship->waiting_for_position = SHIP_INVALID_POSITION;
    ship->moves_budget = 0;

    canal_wake_blocked_ships_waiting_for_position(
        canal,
        old_position
    );

    canal_update_active_direction_if_empty(canal);

    return 1;
}

int canal_finish_ship(
    canal_t* canal,
    ship_t* ship,
    int current_tick
) {
    if (canal == 0 || ship == 0) return 0;

    canal_remove_ship(canal, ship);
    ship_mark_done(ship, current_tick);

    return 1;
}

int canal_preempt_ship(
    canal_t* canal,
    ship_t* ship
) {
    if (canal == 0 || ship == 0) return 0;

    ship->saved_position_index = ship->position_index;

    canal_remove_ship(canal, ship);
    ship_mark_preempted(ship);

    return 1;
}

canal_move_result_t canal_try_move_ship_one_position(
    canal_t* canal,
    ship_t* ship,
    int current_tick
) {
    if (canal == 0 || ship == 0) {
        return CANAL_MOVE_ERROR;
    }

    if (ship->state != SHIP_IN_CANAL) {
        return CANAL_MOVE_NO_ACTION;
    }

    if (ship->moves_budget <= 0) {
        return CANAL_MOVE_NO_ACTION;
    }

    int current_position = ship->position_index;

    if (!canal_is_valid_position(canal, current_position)) {
        return CANAL_MOVE_ERROR;
    }

    int next_position = ship_next_position(ship);

    if (
        ship_position_is_outside(
            ship->spec.direction,
            next_position,
            canal->position_count
        )
    ) {
        canal->positions[current_position].occupied_by = 0;

        ship_register_successful_move(ship);

        canal_wake_blocked_ships_waiting_for_position(
            canal,
            current_position
        );

        canal_finish_ship(canal, ship, current_tick);

        return CANAL_MOVE_EXITED;
    }

    if (!canal_is_position_free(canal, next_position)) {
        ship_mark_blocked(ship, next_position);
        return CANAL_MOVE_BLOCKED;
    }

    canal->positions[current_position].occupied_by = 0;
    canal->positions[next_position].occupied_by = ship;

    ship_set_position(ship, next_position);
    ship_register_successful_move(ship);

    canal_wake_blocked_ships_waiting_for_position(
        canal,
        current_position
    );

    if (ship->thread.remaining_time <= 0) {
        canal_finish_ship(canal, ship, current_tick);
        return CANAL_MOVE_DONE;
    }

    return CANAL_MOVE_MOVED;
}

void canal_wake_blocked_ships_waiting_for_position(
    canal_t* canal,
    int released_position
) {
    if (canal == 0) return;
    if (!canal_is_valid_position(canal, released_position)) return;

    for (int i = 0; i < canal->max_active_ships; i++) {
        ship_t* ship = canal->active_ships[i];

        if (ship == 0) continue;

        if (
            ship->state == SHIP_BLOCKED_BY_POSITION &&
            ship->waiting_for_position == released_position
        ) {
            ship_mark_in_canal(ship);
        }
    }
}

void canal_update_active_direction_if_empty(canal_t* canal) {
    if (canal == 0) return;

    if (canal->active_count == 0) {
        canal->active_direction = SHIP_DIRECTION_NONE;
    }
}