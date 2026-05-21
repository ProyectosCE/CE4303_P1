/**
 * @file scheduler_rr.c
 * @brief Politica Round Robin preemptiva basada en quantum.
 *
 * RR reparte el acceso al canal entre los barcos activos por turnos. Cada barco
 * recibe un quantum al ser admitido y, cuando el quantum expira, el barco
 * solicita preemption para volver a READY y permitir que otro trabajo avance.
 */

#include "os/scheduler/preemptive/scheduler_rr.h"
#include "os/scheduler/ship_scheduler.h"
#include "os/os_log.h"

/**
 * @brief Busca el barco activo que ya solicito ser preemptado por RR.
 * @param scheduler Calendarizador RR en ejecucion.
 * @return Barco activo con quantum agotado y trabajo pendiente, o NULL.
 */
static ship_t* scheduler_rr_choose_preemption_victim(
    struct ship_scheduler* scheduler
) {
    if (scheduler == 0) return 0;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* ship = scheduler->canal.active_ships[i];

        if (ship == 0) continue;

        if (
            ship->preempt_requested &&
            ship->thread.remaining_time > 0
        ) {
            return ship;
        }
    }

    return 0;
}

/**
 * @brief Inicializa el quantum de un barco al momento de su admision.
 * @param scheduler Calendarizador RR en ejecucion.
 * @param ship Barco que entra al canal.
 */
static void scheduler_rr_on_ship_admitted(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    if (scheduler == 0 || ship == 0) return;

    if (scheduler->rr_quantum_ticks > 0) {
        ship->thread.quantum = scheduler->rr_quantum_ticks;
    } else {
        ship->thread.quantum = 1;
    }

    ship->preempt_requested = 0;
}

/**
 * @brief Callback de RR para movimientos que no requiere accion adicional.
 * @param scheduler Calendarizador RR en ejecucion, no utilizado.
 * @param ship Barco movido, no utilizado.
 */
static void scheduler_rr_on_ship_moved(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}


/**
 * @brief Consume un tick de quantum para cada barco activo de RR.
 *
 * Si el quantum llega a cero y el barco aun tiene trabajo pendiente, se marca
 * una solicitud de preemption para que el calendarizador lo retire del canal en
 * la siguiente oportunidad de aplicacion de la politica.
 *
 * @param scheduler Calendarizador RR en ejecucion.
 * @param ship Barco activo sobre el que se actualiza el quantum.
 */
static void scheduler_rr_on_tick(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    if (scheduler == 0 || ship == 0) return;

    if (ship->state != SHIP_IN_CANAL) return;
    if (ship->thread.remaining_time <= 0) return;

    if (ship->thread.quantum > 0) {
        ship->thread.quantum--;
    }

    os_log_tick_event(
        scheduler->current_tick,
        "SHIP_QUANTUM_TICK",
        "id=%d quantum=%d remaining=%d wcet=%d",
        ship->id,
        ship->thread.quantum,
        ship->thread.remaining_time,
        ship->thread.wcet_ticks
    );

    if (
        ship->thread.quantum == 0 &&
        ship->thread.remaining_time > 0
    ) {
        ship->preempt_requested = 1;
    }
}


/*
void scheduler_rr_apply_quantum_tick(ship_scheduler_t* scheduler) {
    if (scheduler == 0) return;
    if (scheduler->kind != SCHEDULER_RR) return;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* ship = scheduler->canal.active_ships[i];

        if (ship == 0) {
            continue;
        }

        if (ship->thread.quantum > 0) {
            ship->thread.quantum--;
        }

        os_log_tick_event(
            scheduler->current_tick,
            "SHIP_QUANTUM_TICK",
            "id=%d quantum=%d remaining=%d wcet=%d",
            ship->id,
            ship->thread.quantum,
            ship->thread.remaining_time,
            ship->thread.wcet_ticks
        );

        if (
            ship->thread.quantum == 0 &&
            ship->thread.remaining_time > 0
        ) {
            ship->preempt_requested = 1;
        }
    }
}
*/

static const scheduler_ops_t g_scheduler_rr_ops = {
    .name = "RR",
    .kind = SCHEDULER_RR,
    .preemptive = 1,
    .select_next = scheduler_ops_select_by_fifo,
    .should_preempt = scheduler_ops_should_preempt_rr,
    .choose_preemption_victim = scheduler_rr_choose_preemption_victim,
    .on_ship_admitted = scheduler_rr_on_ship_admitted,
    .on_ship_moved = scheduler_rr_on_ship_moved,
    .on_tick = scheduler_rr_on_tick
};

/**
 * @brief Devuelve la tabla de operaciones de Round Robin.
 * @return Tabla estatica de la politica Round Robin.
 */
const scheduler_ops_t* scheduler_rr_get_ops(void) {
    return &g_scheduler_rr_ops;
}