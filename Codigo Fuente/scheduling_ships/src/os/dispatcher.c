#include "dispatcher.h"
#include "queue.h"

/**
 * @file dispatcher.c
 * @brief Implementación del dispatcher.
 */

void dispatcher_dispatch_to_canal(canal_t* canal, pcb_t* pcb) {
    if (canal == 0 || pcb == 0) return;

    if (!canal_try_enter(canal, pcb)) {
        // Si no pudo entrar (p.ej. entrada ocupada), vuelve a la cola READY.
        scheduler_add(pcb);
        return;
    }

    // Hook del scheduler: prepara contabilidad dependiente de la política (ej: quantum RR).
    // Solo debe ejecutarse si efectivamente fue despachado al canal.
    scheduler_on_dispatch(pcb);

    // Punto 5: si está bloqueado (celda siguiente ocupada), no puede avanzar.
    // No se permite adelantar barcos: se re-encola para dar CPU a otros que sí puedan progresar.
    if (!canal_can_advance(canal, pcb) && pcb->remaining_time > 0) {
        pcb_t* blocked = canal_remove_current(canal);
        if (blocked != 0) {
            scheduler_add(blocked);
        }
    }
}

void dispatcher_context_switch(canal_t* canal) {
    if (canal == 0) return;

    // Retira el proceso actual del canal y lo marca READY.
    pcb_t* old = canal_remove_current(canal);
    if (old != 0) {
        // Re-encola el proceso para que pueda volver a ejecutarse más adelante.
        scheduler_add(old);
    }

    // Selecciona el siguiente proceso y lo despacha al canal.
    // Punto 5: evitar quedarse ciclando en procesos bloqueados.
    for (int attempts = 0; attempts < MAX_SHIPS; attempts++) {
        pcb_t* next = scheduler_select_next();
        if (next == 0) {
            break;
        }

        dispatcher_dispatch_to_canal(canal, next);

        // Si quedó un proceso corriendo en el canal, terminamos.
        if (!canal_is_free(canal) && canal->current != 0) {
            break;
        }
    }
}
