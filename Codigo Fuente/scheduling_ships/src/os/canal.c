#include "canal.h"
#include "os_log.h"

/**
 * @file canal.c
 * @brief Implementación del canal y ejecución simulada.
 */

void canal_init(canal_t* canal, int length) {
    if (canal == 0) return;

    canal->length = length;
    canal->occupied = 0;
    canal->current = 0;

    if (canal->length <= 0) canal->length = 1;
    if (canal->length > (int)(sizeof(canal->cells) / sizeof(canal->cells[0]))) {
        canal->length = (int)(sizeof(canal->cells) / sizeof(canal->cells[0]));
    }

    for (int i = 0; i < (int)(sizeof(canal->cells) / sizeof(canal->cells[0])); i++) {
        canal->cells[i] = -1;
    }
}

static int canal_pos_in_range(const canal_t* canal, int pos) {
    return (canal != 0 && pos >= 0 && pos < canal->length);
}

static int canal_entry_pos(const canal_t* canal, const pcb_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;
    return (pcb->ship.direction == DIR_RIGHT) ? 0 : (canal->length - 1);
}

static int canal_next_pos(const pcb_t* pcb, int pos) {
    if (pcb == 0) return pos;
    return (pcb->ship.direction == DIR_RIGHT) ? (pos + 1) : (pos - 1);
}

static int canal_place_if_needed(canal_t* canal, pcb_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;

    if (pcb->canal_pos >= 0) {
        if (canal_pos_in_range(canal, pcb->canal_pos) && canal->cells[pcb->canal_pos] == pcb->ship.id) {
            return 1;
        }
        return 0;
    }

    int entry = canal_entry_pos(canal, pcb);
    if (!canal_pos_in_range(canal, entry)) return 0;
    if (canal->cells[entry] != -1) return 0;

    canal->cells[entry] = pcb->ship.id;
    pcb->canal_pos = entry;
    return 1;
}

int canal_try_enter(canal_t* canal, pcb_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;
    if (canal->occupied) return 0;

    // Para "entrar" al canal, primero debe ocupar su posición de entrada.
    if (!canal_place_if_needed(canal, pcb)) return 0;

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

int canal_step_ship(canal_t* canal, pcb_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;
    if (pcb->canal_pos < 0) return 0;
    if (!canal_pos_in_range(canal, pcb->canal_pos)) return 0;

    int current_pos = pcb->canal_pos;
    int next = canal_next_pos(pcb, current_pos);

    // Salida: el siguiente paso sale del canal.
    if (!canal_pos_in_range(canal, next)) {
        canal->cells[current_pos] = -1;
        pcb->canal_pos = -1;
        return 2;
    }

    // Si la celda siguiente está ocupada, está bloqueado.
    if (canal->cells[next] != -1) {
        return 0;
    }

    canal->cells[current_pos] = -1;
    canal->cells[next] = pcb->ship.id;
    pcb->canal_pos = next;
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

    if (canal == 0 || !canal->occupied || canal->current == 0) return 0;

    pcb_t* p = canal->current;

    os_logf(
        "CANAL: barco %d ejecutando (restante=%d quantum=%d)",
        p->ship.id,
        p->remaining_time,
        p->quantum
    );

#if !defined(ARDUINO)
    // En PC (sin vTasks), el avance se simula aquí.
    // Avanza hasta `speed` posiciones por tick (mínimo 1).
    int steps = (p->ship.speed > 0) ? p->ship.speed : 1;
    for (int i = 0; i < steps; i++) {
        int r = canal_step_ship(canal, p);
        if (r == 1) {
            if (p->remaining_time > 0) p->remaining_time--;
        } else if (r == 2) {
            p->remaining_time = 0;
            break;
        } else {
            // Bloqueado: no progresa más este tick.
            break;
        }
    }
#endif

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