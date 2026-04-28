#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "ship.h"

void scheduler_init();
void scheduler_add_ship(ship_t* ship);

// devuelve el siguiente barco a ejecutar
ship_t* scheduler_next();

#endif