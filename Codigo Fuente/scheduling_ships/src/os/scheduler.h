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

// Configuración del scheduler (evita valores "alambrados")
#define SCHEDULER_DEFAULT_RR_QUANTUM_TICKS 3

typedef struct {
    int rr_quantum_ticks;
} scheduler_config_t;

typedef enum {
    SCHED_PREEMPT_NONE = 0,
    SCHED_PREEMPT_PRIORITY,
    SCHED_PREEMPT_SRTN,
    SCHED_PREEMPT_EDF,
    SCHED_PREEMPT_RR_QUANTUM
} scheduler_preempt_reason_t;

void scheduler_init(sched_policy_t policy, const scheduler_config_t* config);
sched_policy_t scheduler_get_policy(void);

void scheduler_add(pcb_t* pcb);

// Submit de nuevas tareas (release/arribo). En EDF aplica control de admisión
// con el test U = sum(C_i/T_i) <= 1 y calcula deadline absoluto.
// running puede ser NULL si no hay tarea ejecutándose.
int scheduler_submit(pcb_t* pcb, int now_ticks, pcb_t* running);

pcb_t* scheduler_peek_best(void);
pcb_t* scheduler_select_next(void);

// Hooks para desacoplar el app loop de detalles por política
void scheduler_on_dispatch(pcb_t* pcb);
scheduler_preempt_reason_t scheduler_check_preemption(pcb_t* running);
scheduler_preempt_reason_t scheduler_tick(pcb_t* running);
const char* scheduler_preempt_reason_to_str_es(scheduler_preempt_reason_t reason);

#endif
