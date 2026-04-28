#include "ship.h"
#include "../platform/interface.h"
#include <stdio.h>

// Crear barco
ship_t ship_create(int id, ship_direction_t dir, int priority, int speed, int canal_length) {
    ship_t s;

    s.id = id;
    s.direction = dir;
    s.priority = priority;
    s.speed = speed;

    // tiempo = largo / velocidad (simplificado)
    if (speed > 0) {
        s.remaining_time = canal_length / speed;
    } else {
        s.remaining_time = canal_length;
    }

    s.state = STATE_WAITING;

    return s;
}

// Convertir enums a texto
static const char* direction_to_str(ship_direction_t dir) {
    return (dir == DIR_LEFT) ? "LEFT" : "RIGHT";
}

static const char* state_to_str(ship_state_t state) {
    switch (state) {
        case STATE_WAITING: return "WAITING";
        case STATE_READY: return "READY";
        case STATE_RUNNING: return "RUNNING";
        case STATE_DONE: return "DONE";
        default: return "UNKNOWN";
    }
}

// Imprimir barco
void ship_print(const ship_t* ship) {
    char buffer[128];

    snprintf(buffer, sizeof(buffer),
        "Ship %d | Dir: %s | Prio: %d | Speed: %d | Time: %d | State: %s",
        ship->id,
        direction_to_str(ship->direction),
        ship->priority,
        ship->speed,
        ship->remaining_time,
        state_to_str(ship->state)
    );

    platform_log(buffer);
}