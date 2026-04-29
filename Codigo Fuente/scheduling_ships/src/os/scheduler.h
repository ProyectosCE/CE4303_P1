#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "pcb.h"

// Políticas disponibles
typedef enum {
    SHIP_SCHED_FIFO,
    SHIP_SCHED_PRIORITY,
    SHIP_SCHED_SJF,
    SHIP_SCHED_SRTN,
    SHIP_SCHED_EDF,
    SHIP_SCHED_RR
} sched_policy_t;

// Quantum por defecto para Round Robin (ticks)
#define SCHED_RR_QUANTUM_TICKS 3

void scheduler_init(sched_policy_t policy);
void scheduler_add(pcb_t* pcb);

// Submit de nuevas tareas (release/arribo). En EDF aplica control de admisión
// con el test U = sum(C_i/T_i) <= 1 y calcula deadline absoluto.
// running puede ser NULL si no hay tarea ejecutándose.
int scheduler_submit(pcb_t* pcb, int now_ticks, pcb_t* running);

pcb_t* scheduler_peek_best(void);
pcb_t* scheduler_select_next(void);

#endif