#ifndef PCB_H
#define PCB_H

#include "ship.h"

typedef struct {
    ship_t ship;          
    int remaining_time;
    ship_state_t state;
} pcb_t;

// Crear PCB a partir de ship
pcb_t pcb_create(const ship_t* ship);

#endif