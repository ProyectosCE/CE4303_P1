#include "os/scheduler/preemptive/scheduler_srtn.h"
#include "os/scheduler/ship_scheduler.h"

static ship_t* scheduler_srtn_choose_preemption_victim(
    struct ship_scheduler* scheduler
) {
    if (scheduler == 0) {
        return 0;
    }

    ship_t* worst = 0;
    int worst_remaining = -1;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* ship = scheduler->canal.active_ships[i];

        if (ship == 0) {
            continue;
        }

        if (
            ship->state != SHIP_IN_CANAL &&
            ship->state != SHIP_BLOCKED_BY_POSITION
        ) {
            continue;
        }

        int remaining =
            scheduler_ops_estimated_remaining_ticks(ship);

        if (worst == 0 || remaining > worst_remaining) {
            worst = ship;
            worst_remaining = remaining;
        }
    }

    return worst;
}

static const scheduler_ops_t g_scheduler_srtn_ops = {
    .name = "SRTN",
    .kind = SCHEDULER_SRTN,
    .is_preemptive = 1,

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