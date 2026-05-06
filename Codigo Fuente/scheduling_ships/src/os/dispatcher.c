#include "dispatcher.h"

/**
 * @file dispatcher.c
 * @brief Implementación del dispatcher.
 */

void dispatcher_dispatch_to_canal(canal_t* canal, pcb_t* pcb) {
    if (canal == 0 || pcb == 0) return;

    // Hook del scheduler: prepara contabilidad dependiente de la política (ej: quantum RR).
    scheduler_on_dispatch(pcb);

    if (!canal_try_enter(canal, pcb)) {
        // Si no pudo entrar (p.ej. entrada ocupada), vuelve a la cola READY.
        scheduler_add(pcb);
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
    pcb_t* next = scheduler_select_next();
    dispatcher_dispatch_to_canal(canal, next);
}
