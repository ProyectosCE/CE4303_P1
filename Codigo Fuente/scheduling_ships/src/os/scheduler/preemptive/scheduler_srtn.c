#include "os/scheduler/preemptive/scheduler_srtn.h"

#include "os/scheduler/ship_scheduler.h"

static int scheduler_srtn_ship_is_active_candidate(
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

static int scheduler_srtn_ready_is_better_than_best(
    const ship_t* candidate,
    const ship_t* current_best
) {
    if (candidate == 0) {
        return 0;
    }

    if (current_best == 0) {
        return 1;
    }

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

    /*
     * Desempate: menor arrival_time, luego menor id.
     */
    if (
        candidate->thread.arrival_time <
        current_best->thread.arrival_time
    ) {
        return 1;
    }

    if (
        candidate->thread.arrival_time >
        current_best->thread.arrival_time
    ) {
        return 0;
    }

    return candidate->id < current_best->id;
}

static int scheduler_srtn_active_is_worse_than_worst(
    const ship_t* candidate,
    const ship_t* current_worst
) {
    if (candidate == 0) {
        return 0;
    }

    if (current_worst == 0) {
        return 1;
    }

    int candidate_remaining =
        scheduler_ops_estimated_remaining_ticks(candidate);

    int worst_remaining =
        scheduler_ops_estimated_remaining_ticks(current_worst);

    if (candidate_remaining > worst_remaining) {
        return 1;
    }

    if (candidate_remaining < worst_remaining) {
        return 0;
    }

    /*
     * Desempate:
     * Si ambos son igual de malos, preemptar el id mayor.
     */
    return candidate->id > current_worst->id;
}

static ship_t* scheduler_srtn_find_best_ready(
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

        if (scheduler_srtn_ready_is_better_than_best(ship, best)) {
            best = ship;
        }
    }

    return best;
}

static ship_t* scheduler_srtn_find_worst_active(
    struct ship_scheduler* scheduler
) {
    if (scheduler == 0) {
        return 0;
    }

    ship_t* worst = 0;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* ship = scheduler->canal.active_ships[i];

        if (!scheduler_srtn_ship_is_active_candidate(ship)) {
            continue;
        }

        if (scheduler_srtn_active_is_worse_than_worst(ship, worst)) {
            worst = ship;
        }
    }

    return worst;
}

static ship_queue_t* scheduler_srtn_get_ready_queue_for_active_direction(
    struct ship_scheduler* scheduler
) {
    if (scheduler == 0) {
        return 0;
    }

    /*
     * SRTN solo compara contra barcos listos de la misma dirección activa.
     * No debe forzar entrada de dirección contraria; eso sigue siendo trabajo
     * de flow_control y del drenado del canal.
     */
    if (scheduler->canal.active_direction == SHIP_DIRECTION_LTR) {
        return &scheduler->ready_left_queue;
    }

    if (scheduler->canal.active_direction == SHIP_DIRECTION_RTL) {
        return &scheduler->ready_right_queue;
    }

    return 0;
}

static ship_t* scheduler_srtn_choose_preemption_victim(
    struct ship_scheduler* scheduler
) {
    if (scheduler == 0) {
        return 0;
    }

    if (scheduler->canal.active_count <= 0) {
        return 0;
    }

    ship_queue_t* ready_queue =
        scheduler_srtn_get_ready_queue_for_active_direction(scheduler);

    ship_t* best_ready =
        scheduler_srtn_find_best_ready(ready_queue);

    if (best_ready == 0) {
        return 0;
    }

    ship_t* worst_active =
        scheduler_srtn_find_worst_active(scheduler);

    if (worst_active == 0) {
        return 0;
    }

    /*
     * Solo preempta si el mejor listo tiene MENOR tiempo restante estimado
     * que el peor activo.
     */
    if (
        scheduler_ops_should_preempt_srtn(
            scheduler,
            worst_active,
            best_ready
        )
    ) {
        return worst_active;
    }

    return 0;
}

static const scheduler_ops_t g_scheduler_srtn_ops = {
    .name = "SRTN",
    .kind = SCHEDULER_SRTN,
    .preemptive = 1,

    .select_next = scheduler_ops_select_by_srtn,
    .should_preempt = scheduler_ops_should_preempt_srtn,
    .choose_preemption_victim = scheduler_srtn_choose_preemption_victim,

    .on_ship_admitted = scheduler_ops_noop_on_ship_admitted,
    .on_ship_moved = scheduler_ops_noop_on_ship_moved,
    .on_tick = scheduler_ops_noop_on_tick
};

const scheduler_ops_t* scheduler_srtn_get_ops(void) {
    return &g_scheduler_srtn_ops;
}