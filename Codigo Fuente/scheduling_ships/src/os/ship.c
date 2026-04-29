#include "ship.h"
#include "os_log.h"

/**
 * @file ship.c
 * @brief Implementación de creación e impresión de barcos.
 */

// Crear barco
ship_t ship_create(int id, ship_direction_t dir, int priority, int speed, int canal_length) {
    ship_t s;

    s.id = id;
    s.direction = dir;
    s.priority = priority;
    s.speed = speed;

    // Tiempo estimado (simplificado): largo / velocidad.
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
    return (dir == DIR_LEFT) ? "IZQUIERDA" : "DERECHA";
}

static const char* state_to_str(ship_state_t state) {
    switch (state) {
        case STATE_WAITING: return "ESPERANDO";
        case STATE_READY: return "LISTO";
        case STATE_RUNNING: return "EJECUTANDO";
        case STATE_DONE: return "TERMINADO";
        default: return "DESCONOCIDO";
    }
}

// Imprimir barco
void ship_print(const ship_t* ship) {
    os_logf(
        "BARCO: %d | Dir: %s | Prio: %d | Vel: %d | Tiempo: %d | Estado: %s",
        ship->id,
        direction_to_str(ship->direction),
        ship->priority,
        ship->speed,
        ship->remaining_time,
        state_to_str(ship->state)
    );
}
