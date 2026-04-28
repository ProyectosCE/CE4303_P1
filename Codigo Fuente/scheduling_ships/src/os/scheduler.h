#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "ship.h"

// Políticas disponibles
typedef enum {
    SCHED_FIFO,
    SCHED_PRIORITY
} sched_policy_t;

void scheduler_init(sched_policy_t policy);
void scheduler_add_ship(ship_t* ship);
ship_t* scheduler_next();

#endif