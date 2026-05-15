/**
 * @file ship_dispatcher.c
 * @brief Módulo de despacho: transición READY -> RUNNING dentro del canal.
 *
 * @details
 * Responsabilidades:
 * - Pedirle al `canal_t` que intente admitir/restaurar un barco.
 * - Si entra, registrar el hilo en el dispatcher ULT para mantener noción de
 *   “current” (compatibilidad/telemetría) y notificar al scheduler.
 * - Si no entra, re-encolar el barco en el scheduler.
 *
 * Este módulo NO decide políticas. Solo ejecuta el “acto” de despacho.
 */

#include "os/ship_dispatcher.h"

#include "os/ship_scheduler.h"


#include <ul_thread_dispatcher.h>

static ul_thread_dispatcher_t g_ship_dispatcher;

/**
 * @brief Inicializa el dispatcher interno de ULT.
 *
 * @details Llamar una vez al arranque antes de despachar barcos.
 */
void ship_dispatcher_init(void) {
    ul_thread_dispatcher_init(&g_ship_dispatcher);
}


/**
 * @brief Intenta despachar un barco hacia el canal (enter o restore).
 *
 * @details
 * - Si `pcb->has_saved_position` es verdadero, intenta restauración.
 * - En caso contrario, intenta entrada nueva.
 * - Si falla (celda ocupada, dirección incompatible, canal lleno, etc.),
 *   el barco vuelve a READY en el scheduler.
 * - Si tiene éxito, se marca el hilo como “current” en el dispatcher ULT y
 *   se notifica al scheduler para contabilidad (quantum, etc.).
 *
 * @param canal Canal destino.
 * @param pcb Barco/hilo a despachar.
 * @param now_ticks Tick actual (para logs y deadlines).
 */
void ship_dispatcher_dispatch_to_canal(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks
) {
    if (canal == 0 || pcb == 0) return;

    int ok = 0;

    /* Restauración tras preempción (PRIORITY/SRTN/EDF/RR) o WAIT_RESTORE. */
    if (pcb->has_saved_position) {
        ok = canal_try_restore_ship(
            canal,
            pcb,
            now_ticks
        );
    } else {
        ok = canal_try_enter_new(
            canal,
            pcb,
            now_ticks
        );
    }

    if (!ok) {
        (void)ship_scheduler_add(pcb);
        return;
    }

    (void)ul_thread_dispatcher_dispatch(
        &g_ship_dispatcher,
        &pcb->thread
    );

    ship_scheduler_on_dispatch(pcb);
}


/**
 * @brief Notifica al dispatcher que un barco terminó.
 *
 * @details
 * Si el hilo terminado coincide con el “current” del dispatcher ULT, lo limpia.
 * Esto evita que el OS piense que aún hay un hilo “actual” ejecutando.
 */
void ship_dispatcher_on_finished(
    ship_thread_t* pcb
) {
    if (pcb == 0) return;

    ul_thread_dispatcher_clear_if_current(
        &g_ship_dispatcher,
        &pcb->thread
    );
}