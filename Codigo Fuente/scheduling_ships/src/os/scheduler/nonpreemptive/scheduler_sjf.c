#include "os/scheduler/nonpreemptive/scheduler_sjf.h"

#include "os/scheduler/ship_scheduler.h"

static int scheduler_sjf_should_preempt(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
) {
    (void)scheduler;
    (void)active_ship;
    (void)ready_candidate;

    return 0;
}

static ship_t* scheduler_sjf_choose_preemption_victim(
    struct ship_scheduler* scheduler
) {
    (void)scheduler;

    return 0;
}

static const scheduler_ops_t g_scheduler_sjf_ops = {
    .name = "SJF",
    .kind = SCHEDULER_SJF,
    .preemptive = 0,

    .select_next = scheduler_ops_select_by_sjf,
    .should_preempt = scheduler_sjf_should_preempt,
    .choose_preemption_victim = scheduler_sjf_choose_preemption_victim,

    .on_ship_admitted = scheduler_ops_noop_on_ship_admitted,
    .on_ship_moved = scheduler_ops_noop_on_ship_moved,
    .on_tick = scheduler_ops_noop_on_tick
};

const scheduler_ops_t* scheduler_sjf_get_ops(void) {
    return &g_scheduler_sjf_ops;
}