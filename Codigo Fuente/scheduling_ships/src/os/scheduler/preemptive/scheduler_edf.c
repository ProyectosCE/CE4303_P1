/**
 * @file scheduler_edf.c
 * @brief Politica EDF preemptiva basada en deadlines absolutos.
 *
 * EDF (Earliest Deadline First) selecciona para ejecucion el barco listo con
 * el deadline absoluto mas cercano. Cuando el canal ya esta ocupado, permite
 * expulsar al activo con el deadline mas lejano si aparece un candidato mas
 * urgente en la misma direccion activa.
 */

#include "os/scheduler/preemptive/scheduler_edf.h"

#include "os/scheduler/ship_scheduler.h"
#include "os/os_log.h"

/**
 * @brief Indica si un barco activo puede considerarse para preemption EDF.
 * @param ship Barco a evaluar.
 * @return 1 si el barco esta en el canal o bloqueado por posicion, 0 en caso contrario.
 */
static int scheduler_edf_ship_is_active_candidate(
    const ship_t* ship
) {
    if (ship == 0) {
        return 0;
    }

    return (
        ship->state == SHIP_IN_CANAL ||
        ship->state == SHIP_BLOCKED_BY_POSITION
    );
}

/**
 * @brief Compara dos barcos listos por el deadline absoluto mas cercano.
 * @param candidate Barco candidato a la seleccion.
 * @param current_best Mejor opcion encontrada hasta ahora.
 * @return 1 si el candidato vence antes que la mejor opcion actual.
 */
static int scheduler_edf_ready_is_better_than_best(
    const ship_t* candidate,
    const ship_t* current_best
) {
    return scheduler_ops_better_by_earliest_deadline(
        candidate,
        current_best,
        0
    );
}

/**
 * @brief Compara dos barcos activos y devuelve el que es peor para EDF.
 * @param candidate Barco candidato a ser expulsado.
 * @param current_worst Peor barco encontrado hasta el momento.
 * @return 1 si el candidato tiene deadline mas lejano o peor desempate.
 */
static int scheduler_edf_active_is_worse_than_worst(
    const ship_t* candidate,
    const ship_t* current_worst
) {
    if (candidate == 0) {
        return 0;
    }

    if (current_worst == 0) {
        return 1;
    }

    /*
     * Para escoger víctima EDF, el peor activo es el que tiene
     * deadline absoluto más lejano.
     */
    if (candidate->thread.abs_deadline > current_worst->thread.abs_deadline) {
        return 1;
    }

    if (candidate->thread.abs_deadline < current_worst->thread.abs_deadline) {
        return 0;
    }

    /*
     * Desempate: preemptar el id mayor.
     */
    return candidate->id > current_worst->id;
}

/**
 * @brief Obtiene la cola READY que corresponde a la direccion activa del canal.
 * @param scheduler Calendarizador EDF en ejecucion.
 * @return Cola READY de la direccion activa, o NULL si no hay direccion activa.
 */
static ship_queue_t* scheduler_edf_get_ready_queue_for_active_direction(
    struct ship_scheduler* scheduler
) {
    if (scheduler == 0) {
        return 0;
    }

    /*
     * Igual que SRTN:
     * EDF no fuerza cambio de dirección. El flow_control decide cuándo
     * se puede cambiar de lado.
     */
    if (scheduler->canal.active_direction == SHIP_DIRECTION_LTR) {
        return &scheduler->ready_left_queue;
    }

    if (scheduler->canal.active_direction == SHIP_DIRECTION_RTL) {
        return &scheduler->ready_right_queue;
    }

    return 0;
}

/**
 * @brief Busca el barco listo con el deadline absoluto mas cercano.
 * @param ready_queue Cola de barcos listos de la direccion activa.
 * @return Barco con deadline mas temprano, o NULL si la cola esta vacia.
 */
static ship_t* scheduler_edf_find_best_ready(
    ship_queue_t* ready_queue
) {
    if (ready_queue == 0) {
        return 0;
    }

    ship_t* best = 0;

    for (
        ship_queue_node_t* node = ready_queue->head;
        node != 0;
        node = node->next
    ) {
        ship_t* ship = node->ship;

        if (ship == 0) {
            continue;
        }

        if (scheduler_edf_ready_is_better_than_best(ship, best)) {
            best = ship;
        }
    }

    return best;
}

/**
 * @brief Busca el peor barco activo para usarlo como posible victima EDF.
 * @param scheduler Calendarizador EDF en ejecucion.
 * @return Barco activo con deadline mas lejano, o NULL si no existe candidato.
 */
static ship_t* scheduler_edf_find_worst_active(
    struct ship_scheduler* scheduler
) {
    if (scheduler == 0) {
        return 0;
    }

    ship_t* worst = 0;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* ship = scheduler->canal.active_ships[i];

        if (!scheduler_edf_ship_is_active_candidate(ship)) {
            continue;
        }

        if (scheduler_edf_active_is_worse_than_worst(ship, worst)) {
            worst = ship;
        }
    }

    return worst;
}

/**
 * @brief Decide si debe expulsarse un barco activo para dejar entrar al mas urgente.
 * @param scheduler Calendarizador EDF en ejecucion.
 * @return Barco victima si la preemption es conveniente, o NULL en caso contrario.
 */
static ship_t* scheduler_edf_choose_preemption_victim(
    struct ship_scheduler* scheduler
) {
    if (scheduler == 0) {
        return 0;
    }
    if (scheduler->canal.active_count <= 0) {
        return 0;
    }

    ship_queue_t* ready_queue =
        scheduler_edf_get_ready_queue_for_active_direction(scheduler);

    ship_t* best_ready =
        scheduler_edf_find_best_ready(ready_queue);

    if (best_ready == 0) {
        return 0;
    }

    ship_t* worst_active =
        scheduler_edf_find_worst_active(scheduler);

    if (worst_active == 0) {
        return 0;
    }

    int should_preempt =
        scheduler_ops_should_preempt_edf(
            scheduler,
            worst_active,
            best_ready
        );

    os_log_tick_event(
        scheduler->current_tick,
        "EDF_PREEMPT_CHECK",
        "active=%d active_deadline=%d candidate=%d candidate_deadline=%d should=%d",
        worst_active->id,
        worst_active->thread.abs_deadline,
        best_ready->id,
        best_ready->thread.abs_deadline,
        should_preempt
    );

    if (should_preempt) {
        return worst_active;
    }

    return 0;
}

/**
 * @brief Devuelve la tabla de operaciones de la politica EDF.
 * @return Tabla estatica con la implementacion de EDF.
 */

static const scheduler_ops_t g_scheduler_edf_ops = {
    .name = "EDF",
    .kind = SCHEDULER_EDF,
    .preemptive = 1,

    .select_next = scheduler_ops_select_by_edf,
    .should_preempt = scheduler_ops_should_preempt_edf,
    .choose_preemption_victim = scheduler_edf_choose_preemption_victim,

    .on_ship_admitted = scheduler_ops_noop_on_ship_admitted,
    .on_ship_moved = scheduler_ops_noop_on_ship_moved,
    .on_quantum_expired = scheduler_ops_noop_on_quantum_expired,
    .on_tick = scheduler_ops_noop_on_tick
};

const scheduler_ops_t* scheduler_edf_get_ops(void) {
    return &g_scheduler_edf_ops;
}