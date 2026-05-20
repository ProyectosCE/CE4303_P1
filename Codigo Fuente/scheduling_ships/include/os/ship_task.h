#ifndef OS_SHIP_TASK_H
#define OS_SHIP_TASK_H

#include "os/ship.h"
#include "os/canal.h"

typedef enum {
    SHIP_STEP_NO_ACTION = 0,
    SHIP_STEP_MOVED,
    SHIP_STEP_BLOCKED,
    SHIP_STEP_EXITED,
    SHIP_STEP_DONE,
    SHIP_STEP_PREEMPT_REQUESTED,
    SHIP_STEP_ERROR
} ship_step_result_t;

void ship_task_prepare_tick(ship_t* ship);

int ship_task_can_run(const ship_t* ship);

ship_step_result_t ship_task_step(
    canal_t* canal,
    ship_t* ship,
    int current_tick
);

const char* ship_step_result_to_string(
    ship_step_result_t result
);

#endif