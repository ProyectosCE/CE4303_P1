#include "os/scheduler/scheduler_ops.h"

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

int scheduler_ops_should_preempt_srtn(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
) {
    (void)scheduler;

    if (active_ship == 0 || ready_candidate == 0) {
        return 0;
    }

    /*
     * SRTN preempta si el candidato listo tiene menor tiempo restante
     * estimado:
     *
     *   ceil(remaining_time / speed)
     *
     * que el barco activo.
     */
    return scheduler_ops_better_by_estimated_remaining_time(
        ready_candidate,
        active_ship,
        0
    );
}

int scheduler_ops_should_preempt_edf(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
) {
    (void)scheduler;

    if (active_ship == 0 || ready_candidate == 0) {
        return 0;
    }

    /*
     * EDF solo preempta si el candidato listo tiene deadline
     * absoluto más cercano que el barco activo.
     */
    return scheduler_ops_better_by_earliest_deadline(
        ready_candidate,
        active_ship,
        0
    );
}

void scheduler_ops_noop_on_ship_admitted(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}

void scheduler_ops_noop_on_ship_moved(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}


/*
void scheduler_ops_noop_on_quantum_expired(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}
*/

void scheduler_ops_noop_on_tick(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}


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

static int scheduler_ops_sjf_is_better(
    const ship_t* candidate,
    const ship_t* current_best
) {
    if (candidate == 0) {
        return 0;
    }

    if (current_best == 0) {
        return 1;
    }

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

    /*
     * Desempate 1:
     * menor arrival_time_ticks.
     */
    if (
        candidate->spec.arrival_time_ticks <
        current_best->spec.arrival_time_ticks
    ) {
        return 1;
    }

    if (
        candidate->spec.arrival_time_ticks >
        current_best->spec.arrival_time_ticks
    ) {
        return 0;
    }

    /*
     * Desempate 2:
     * menor id.
     */
    return candidate->id < current_best->id;
}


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