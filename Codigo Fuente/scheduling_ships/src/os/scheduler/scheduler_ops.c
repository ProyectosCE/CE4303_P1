/**
 * @file scheduler_ops.c
 * @brief Utilidades comunes de seleccion, comparacion y preemption usadas por los calendarizadores.
 *
 * Este modulo no implementa una politica completa por si mismo. En su lugar,
 * concentra las rutinas de comparacion y ayuda que reutilizan FCFS, PRIORITY,
 * SJF, SRTN, RR y EDF para decidir que barco debe entrar al canal, cual es el
 * candidato mas conveniente y cuando corresponde interrumpir un activo.
 */

#include "os/scheduler/scheduler_ops.h"

/**
 * @brief Resuelve empates entre dos barcos usando tiempo de llegada e ID.
 * @param candidate Barco candidato a ganar la comparacion.
 * @param current_best Barco que actualmente lidera la seleccion.
 * @return 1 si el candidato debe preferirse, 0 en caso contrario.
 */
static int scheduler_ops_tie_break(
    const ship_t* candidate,
    const ship_t* current_best
) {
    if (candidate == 0) return 0;
    if (current_best == 0) return 1;

    if (candidate->thread.arrival_time < current_best->thread.arrival_time) {
        return 1;
    }

    if (candidate->thread.arrival_time > current_best->thread.arrival_time) {
        return 0;
    }

    return candidate->id < current_best->id;
}

/**
 * @brief Compara dos barcos por prioridad de ejecucion.
 * @param candidate Barco que compite por la seleccion.
 * @param current_best Mejor opcion encontrada hasta el momento.
 * @param ctx Contexto extra no utilizado.
 * @return 1 si el candidato tiene mayor prioridad, 0 en caso contrario.
 */
int scheduler_ops_better_by_priority(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
) {
    (void)ctx;

    if (candidate == 0) return 0;
    if (current_best == 0) return 1;

    if (candidate->thread.priority > current_best->thread.priority) {
        return 1;
    }

    if (candidate->thread.priority < current_best->thread.priority) {
        return 0;
    }

    return scheduler_ops_tie_break(candidate, current_best);
}

/**
 * @brief Compara dos barcos por el menor tiempo total estimado de servicio.
 * @param candidate Barco candidato.
 * @param current_best Mejor opcion actual.
 * @param ctx Contexto extra no utilizado.
 * @return 1 si el candidato requiere menos trabajo total estimado.
 */
int scheduler_ops_better_by_service_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
) {
    (void)ctx;

    if (candidate == 0) return 0;
    if (current_best == 0) return 1;

    if (candidate->thread.service_time < current_best->thread.service_time) {
        return 1;
    }

    if (candidate->thread.service_time > current_best->thread.service_time) {
        return 0;
    }

    return scheduler_ops_tie_break(candidate, current_best);
}

/**
 * @brief Compara dos barcos por el menor tiempo restante estimado.
 * @param candidate Barco candidato.
 * @param current_best Mejor opcion actual.
 * @param ctx Contexto extra no utilizado.
 * @return 1 si el candidato tiene menos trabajo restante estimado.
 */
int scheduler_ops_better_by_remaining_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
) {
    (void)ctx;

    if (candidate == 0) return 0;
    if (current_best == 0) return 1;

    if (
        candidate->thread.remaining_time <
        current_best->thread.remaining_time
    ) {
        return 1;
    }

    if (
        candidate->thread.remaining_time >
        current_best->thread.remaining_time
    ) {
        return 0;
    }

    return scheduler_ops_tie_break(candidate, current_best);
}

/**
 * @brief Compara dos barcos por la fecha limite absoluta mas temprana.
 * @param candidate Barco candidato.
 * @param current_best Mejor opcion actual.
 * @param ctx Contexto extra no utilizado.
 * @return 1 si el candidato vence antes que la mejor opcion actual.
 */
int scheduler_ops_better_by_earliest_deadline(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
) {
    (void)ctx;

    if (candidate == 0) return 0;
    if (current_best == 0) return 1;

    if (candidate->thread.abs_deadline < current_best->thread.abs_deadline) {
        return 1;
    }

    if (candidate->thread.abs_deadline > current_best->thread.abs_deadline) {
        return 0;
    }

    return scheduler_ops_tie_break(candidate, current_best);
}

/**
 * @brief Calcula una division entera con redondeo hacia arriba.
 * @param numerator Numerador de la division.
 * @param denominator Denominador de la division.
 * @return Cociente redondeado hacia arriba, o un valor saturado si el
 * denominador no es valido.
 */
static int scheduler_ops_ceil_div(
    int numerator,
    int denominator
) {
    if (denominator <= 0) {
        return 0x7fffffff;
    }

    if (numerator <= 0) {
        return 0;
    }

    return (numerator + denominator - 1) / denominator;
}

/**
 * @brief Estima el tiempo total de ejecucion de un barco en ticks.
 * @param ship Barco que se desea estimar.
 * @return Tiempo total estimado, o un valor saturado si el barco es nulo.
 */
int scheduler_ops_estimated_total_ticks(
    const ship_t* ship
) {
    if (ship == 0) {
        return 0x7fffffff;
    }

    int total_work = ship->thread.wcet_ticks;

    if (total_work <= 0) {
        total_work = ship->spec.wcet_ticks;
    }

    return scheduler_ops_ceil_div(
        total_work,
        ship->spec.speed
    );
}

/**
 * @brief Estima el tiempo restante de ejecucion de un barco en ticks.
 * @param ship Barco que se desea estimar.
 * @return Tiempo restante estimado, o un valor saturado si el barco es nulo.
 */
int scheduler_ops_estimated_remaining_ticks(
    const ship_t* ship
) {
    if (ship == 0) {
        return 0x7fffffff;
    }

    return scheduler_ops_ceil_div(
        ship->thread.remaining_time,
        ship->spec.speed
    );
}

/**
 * @brief Compara dos barcos por el menor tiempo total estimado de servicio.
 * @param candidate Barco candidato.
 * @param current_best Mejor opcion actual.
 * @param ctx Contexto extra no utilizado.
 * @return 1 si el candidato tiene menor costo total estimado.
 */
int scheduler_ops_better_by_estimated_total_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
) {
    (void)ctx;

    if (candidate == 0) return 0;
    if (current_best == 0) return 1;

    int candidate_cost =
        scheduler_ops_estimated_total_ticks(candidate);

    int best_cost =
        scheduler_ops_estimated_total_ticks(current_best);

    if (candidate_cost < best_cost) {
        return 1;
    }

    if (candidate_cost > best_cost) {
        return 0;
    }

    return scheduler_ops_tie_break(candidate, current_best);
}

/**
 * @brief Compara dos barcos por el menor tiempo restante estimado.
 * @param candidate Barco candidato.
 * @param current_best Mejor opcion actual.
 * @param ctx Contexto extra no utilizado.
 * @return 1 si el candidato tiene menos tiempo restante estimado.
 */
int scheduler_ops_better_by_estimated_remaining_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
) {
    (void)ctx;

    if (candidate == 0) return 0;
    if (current_best == 0) return 1;

    int candidate_remaining =
        scheduler_ops_estimated_remaining_ticks(candidate);

    int best_remaining =
        scheduler_ops_estimated_remaining_ticks(current_best);

    if (candidate_remaining < best_remaining) {
        return 1;
    }

    if (candidate_remaining > best_remaining) {
        return 0;
    }

    return scheduler_ops_tie_break(candidate, current_best);
}

/**
 * @brief Selecciona el primer barco disponible en la cola READY.
 * @param scheduler Calendarizador propietario de la cola, no utilizado.
 * @param ready_queue Cola de espera desde la que se extrae el siguiente barco.
 * @return Barco en la cabeza de la cola, o NULL si la cola esta vacia.
 */
ship_t* scheduler_ops_select_by_fifo(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
) {
    (void)scheduler;

    if (ready_queue == 0) {
        return 0;
    }

    return ship_queue_pop_front(ready_queue);
}

/**
 * @brief Selecciona el barco con mayor prioridad desde la cola READY.
 * @param scheduler Calendarizador propietario de la cola, no utilizado.
 * @param ready_queue Cola de espera desde la que se extrae el siguiente barco.
 * @return Barco con mayor prioridad, o NULL si la cola esta vacia.
 */
ship_t* scheduler_ops_select_by_priority(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
) {
    (void)scheduler;

    if (ready_queue == 0) {
        return 0;
    }

    return ship_queue_remove_best(
        ready_queue,
        scheduler_ops_better_by_priority,
        0
    );
}

/**
 * @brief Selecciona el barco con menor tiempo total estimado de servicio.
 * @param scheduler Calendarizador propietario de la cola, no utilizado.
 * @param ready_queue Cola de espera desde la que se extrae el siguiente barco.
 * @return Barco con menor costo estimado, o NULL si la cola esta vacia.
 */
ship_t* scheduler_ops_select_by_sjf(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
) {
    (void)scheduler;

    if (ready_queue == 0) {
        return 0;
    }

    return ship_queue_remove_best(
        ready_queue,
        scheduler_ops_better_by_estimated_total_time,
        0
    );
}

/**
 * @brief Selecciona el barco con menor tiempo restante estimado.
 * @param scheduler Calendarizador propietario de la cola, no utilizado.
 * @param ready_queue Cola de espera desde la que se extrae el siguiente barco.
 * @return Barco con menor tiempo restante estimado, o NULL si la cola esta vacia.
 */
ship_t* scheduler_ops_select_by_srtn(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
) {
    (void)scheduler;

    if (ready_queue == 0) {
        return 0;
    }

    return ship_queue_remove_best(
        ready_queue,
        scheduler_ops_better_by_estimated_remaining_time,
        0
    );
}

/**
 * @brief Selecciona el barco con deadline absoluto mas cercano.
 * @param scheduler Calendarizador propietario de la cola, no utilizado.
 * @param ready_queue Cola de espera desde la que se extrae el siguiente barco.
 * @return Barco con deadline mas temprano, o NULL si la cola esta vacia.
 */
ship_t* scheduler_ops_select_by_edf(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
) {
    (void)scheduler;

    if (ready_queue == 0) {
        return 0;
    }

    return ship_queue_remove_best(
        ready_queue,
        scheduler_ops_better_by_earliest_deadline,
        0
    );
}

/**
 * @brief Decide si RR debe expulsar al barco activo por expiracion de quantum.
 * @param scheduler Calendarizador propietario del barco, no utilizado.
 * @param active_ship Barco actualmente activo.
 * @param ready_candidate Candidato listo, no utilizado.
 * @return 1 si el quantum se agoto y aun queda trabajo por hacer.
 */
int scheduler_ops_should_preempt_rr(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
) {
    (void)scheduler;
    (void)ready_candidate;

    if (active_ship == 0) {
        return 0;
    }

    return (
        active_ship->preempt_requested &&
        active_ship->thread.remaining_time > 0
    );
}

/**
 * @brief Decide si SRTN debe preemptar al barco activo por un candidato mejor.
 * @param scheduler Calendarizador propietario, no utilizado.
 * @param active_ship Barco activo actualmente.
 * @param ready_candidate Barco listo que podria adelantarlo.
 * @return 1 si el candidato tiene menos tiempo restante estimado.
 */
int scheduler_ops_should_preempt_srtn(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
) {
    (void)scheduler;

    if (active_ship == 0 || ready_candidate == 0) {
        return 0;
    }

    return scheduler_ops_better_by_estimated_remaining_time(
        ready_candidate,
        active_ship,
        0
    );
}

/**
 * @brief Decide si EDF debe preemptar al barco activo por un deadline mejor.
 * @param scheduler Calendarizador propietario, no utilizado.
 * @param active_ship Barco activo actualmente.
 * @param ready_candidate Barco listo que podria adelantarlo.
 * @return 1 si el candidato vence antes que el barco activo.
 */
int scheduler_ops_should_preempt_edf(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
) {
    (void)scheduler;

    if (active_ship == 0 || ready_candidate == 0) {
        return 0;
    }

    return scheduler_ops_better_by_earliest_deadline(
        ready_candidate,
        active_ship,
        0
    );
}

/**
 * @brief Callback sin efecto para notificar admision de un barco.
 * @param scheduler Calendarizador que emite la notificacion.
 * @param ship Barco admitido al canal.
 */
void scheduler_ops_noop_on_ship_admitted(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}

/**
 * @brief Callback sin efecto para notificar movimiento de un barco.
 * @param scheduler Calendarizador que emite la notificacion.
 * @param ship Barco que realizo un avance.
 */
void scheduler_ops_noop_on_ship_moved(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}

/**
 * @brief Callback sin efecto para notificar expiracion de quantum.
 * @param scheduler Calendarizador que emite la notificacion.
 * @param ship Barco afectado por el quantum.
 */
void scheduler_ops_noop_on_quantum_expired(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}

/**
 * @brief Callback sin efecto para notificar el paso de un tick.
 * @param scheduler Calendarizador que emite la notificacion.
 * @param ship Barco sobre el que corre el callback.
 */
void scheduler_ops_noop_on_tick(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}