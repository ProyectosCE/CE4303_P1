#include "os/scheduler/preemptive/scheduler_rr.h"
#include "os/scheduler/ship_scheduler.h"
#include "os/os_log.h"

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

static void scheduler_rr_on_ship_moved(
    struct ship_scheduler* scheduler,
    ship_t* ship
) {
    (void)scheduler;
    (void)ship;
}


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

const scheduler_ops_t* scheduler_rr_get_ops(void) {
    return &g_scheduler_rr_ops;
}