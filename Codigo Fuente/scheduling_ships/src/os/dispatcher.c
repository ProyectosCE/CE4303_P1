#include "dispatcher.h"

void dispatcher_dispatch_to_canal(canal_t* canal, pcb_t* pcb, sched_policy_t policy) {
    if (canal == 0 || pcb == 0) return;

    if (policy == SHIP_SCHED_RR) {
        pcb->quantum = SCHED_RR_QUANTUM_TICKS;
    } else {
        pcb->quantum = 0;
    }

    canal_try_enter(canal, pcb);
}

void dispatcher_context_switch(canal_t* canal, sched_policy_t policy) {
    if (canal == 0) return;

    pcb_t* old = canal_remove_current(canal);
    if (old != 0) {
        scheduler_add(old);
    }

    pcb_t* next = scheduler_select_next();
    dispatcher_dispatch_to_canal(canal, next, policy);
}
