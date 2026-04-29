#include "canal.h"
#include "../platform/interface.h"
#include <stdio.h>

void canal_init(canal_t* canal, int length) {
    canal->length = length;
    canal->occupied = 0;
    canal->current = 0;
}

int canal_try_enter(canal_t* canal, pcb_t* pcb) {
    if (canal->occupied) return 0;

    canal->occupied = 1;
    canal->current = pcb;

    pcb->state = STATE_RUNNING;

    char buffer[128];
    snprintf(buffer, sizeof(buffer),
        "Barco %d ENTRA (prio=%d speed=%d time=%d quantum=%d)",
        pcb->ship.id,
        pcb->ship.priority,
        pcb->ship.speed,
        pcb->remaining_time,
        pcb->quantum
    );

    platform_log(buffer);
    return 1;
}

// remover proceso actual (preemption)
pcb_t* canal_remove_current(canal_t* canal) {

    if (!canal->occupied || canal->current == 0) {
        return 0;
    }

    pcb_t* p = canal->current;

    char buffer[128];
    snprintf(buffer, sizeof(buffer),
        "Barco %d PREEMPTED (restante=%d quantum=%d)",
        p->ship.id,
        p->remaining_time,
        p->quantum
    );
    platform_log(buffer);

    p->state = STATE_READY;

    canal->occupied = 0;
    canal->current = 0;

    return p;
}

void canal_update(canal_t* canal) {

    if (!canal->occupied || canal->current == 0) return;

    pcb_t* p = canal->current;

    char buffer[128];

    snprintf(buffer, sizeof(buffer),
        "Barco %d en canal... restante=%d quantum=%d",
        p->ship.id,
        p->remaining_time,
        p->quantum
    );
    platform_log(buffer);

    // AVANZA TIEMPO
    p->remaining_time--;

    // TERMINÓ
    if (p->remaining_time <= 0) {

        snprintf(buffer, sizeof(buffer),
            "Barco %d SALE",
            p->ship.id
        );
        platform_log(buffer);

        p->state = STATE_DONE;

        canal->occupied = 0;
        canal->current = 0;
    }
}

int canal_is_free(canal_t* canal) {
    return canal->occupied == 0;
}