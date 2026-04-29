#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "pcb.h"

// Políticas disponibles
typedef enum {
    SCHED_FIFO,
    SCHED_PRIORITY,
    SCHED_SJF,
    SCHED_SRTN,
    SCHED_RR
} sched_policy_t;

// Quantum por defecto para Round Robin (ticks)
#define SCHED_RR_QUANTUM_TICKS 3

void scheduler_init(sched_policy_t policy);
void scheduler_add(pcb_t* pcb);

pcb_t* scheduler_peek_best(void);
pcb_t* scheduler_select_next(void);

#endif