#ifndef OS_SCHEDULER_RR_H
#define OS_SCHEDULER_RR_H

#include "os/scheduler/scheduler_ops.h"
#include "os/scheduler/ship_scheduler.h"

const scheduler_ops_t* scheduler_rr_get_ops(void);
// void scheduler_rr_apply_quantum_tick(ship_scheduler_t* scheduler);

#endif