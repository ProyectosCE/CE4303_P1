#include "canal.h"
#include "os_log.h"

/**
 * @file canal.c
 * @brief Implementación del canal y ejecución simulada.
 */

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
    pcb->ship.state = pcb->state;

    os_logf(
        "CANAL: barco %d entra (prio=%d vel=%d restante=%d quantum=%d)",
        pcb->ship.id,
        pcb->ship.priority,
        pcb->ship.speed,
        pcb->remaining_time,
        pcb->quantum
    );
    return 1;
}

// remover proceso actual (preemption)
pcb_t* canal_remove_current(canal_t* canal) {

    if (!canal->occupied || canal->current == 0) {
        return 0;
    }

    pcb_t* p = canal->current;

    os_logf(
        "CANAL: barco %d preemptado (restante=%d quantum=%d)",
        p->ship.id,
        p->remaining_time,
        p->quantum
    );

    p->state = STATE_READY;
    p->ship.state = p->state;

    canal->occupied = 0;
    canal->current = 0;

    return p;
}

pcb_t* canal_update(canal_t* canal) {

    if (!canal->occupied || canal->current == 0) return 0;

    pcb_t* p = canal->current;

    os_logf(
        "CANAL: barco %d ejecutando (restante=%d quantum=%d)",
        p->ship.id,
        p->remaining_time,
        p->quantum
    );

    // Avanza 1 tick de ejecución del proceso en el canal.
    p->remaining_time--;

    // Si terminó su ejecución, libera el canal.
    if (p->remaining_time <= 0) {

        os_logf("CANAL: barco %d sale", p->ship.id);

        p->state = STATE_DONE;
        p->ship.state = p->state;

        canal->occupied = 0;
        canal->current = 0;

        return p;
    }

    return 0;
}

int canal_is_free(canal_t* canal) {
    return canal->occupied == 0;
}