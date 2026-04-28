#ifndef SHIP_H
#define SHIP_H

typedef enum {
    DIR_LEFT,
    DIR_RIGHT
} ship_direction_t;

typedef enum {
    STATE_WAITING,
    STATE_READY,
    STATE_RUNNING,
    STATE_DONE
} ship_state_t;

typedef struct {
    int id;
    ship_direction_t direction;
    int priority;
    int speed;
    int remaining_time;
    ship_state_t state;
} ship_t;

// Crear un barco
ship_t ship_create(int id, ship_direction_t dir, int priority, int speed, int canal_length);

// Imprimir info del barco
void ship_print(const ship_t* ship);

#endif