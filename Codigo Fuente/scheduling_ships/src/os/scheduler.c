#include "scheduler.h"
#include "queue.h"
#include "../platform/interface.h"

// Dos colas: izquierda y derecha
static queue_t queue_left;
static queue_t queue_right;

// Para alternar dirección (simple política inicial)
static int last_direction = -1;

void scheduler_init() {
    queue_init(&queue_left);
    queue_init(&queue_right);
}

// Agregar barco según dirección
void scheduler_add_ship(ship_t* ship) {

    if (ship->direction == DIR_LEFT) {
        queue_enqueue(&queue_left, ship);
        platform_log("Enqueue LEFT");
    } else {
        queue_enqueue(&queue_right, ship);
        platform_log("Enqueue RIGHT");
    }
}

// Política simple:
// 1. Si ambas colas tienen barcos -> alternar
// 2. Si solo una tiene -> usar esa
ship_t* scheduler_next() {

    int left_empty = queue_is_empty(&queue_left);
    int right_empty = queue_is_empty(&queue_right);

    if (left_empty && right_empty) {
        return 0;
    }

    // Ambas tienen -> alternar
    if (!left_empty && !right_empty) {

        if (last_direction == DIR_LEFT) {
            last_direction = DIR_RIGHT;
            return queue_dequeue(&queue_right);
        } else {
            last_direction = DIR_LEFT;
            return queue_dequeue(&queue_left);
        }
    }

    // Solo LEFT
    if (!left_empty) {
        last_direction = DIR_LEFT;
        return queue_dequeue(&queue_left);
    }

    // Solo RIGHT
    last_direction = DIR_RIGHT;
    return queue_dequeue(&queue_right);
}