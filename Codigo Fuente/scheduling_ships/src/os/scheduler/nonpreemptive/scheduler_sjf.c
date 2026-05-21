#include "os/scheduler/nonpreemptive/scheduler_sjf.h"
#include "os/scheduler/ship_scheduler.h"

static const scheduler_ops_t g_scheduler_sjf_ops = {
    .name = "SJF",
    .kind = SCHEDULER_SJF,
    .is_preemptive = 0,

    .select_next = scheduler_ops_select_by_sjf,
    .should_preempt = scheduler_ops_never_preempt,
    .choose_preemption_victim = scheduler_ops_no_preemption_victim,

    .on_ship_admitted = scheduler_ops_noop_on_ship_admitted,
    .on_ship_moved = scheduler_ops_noop_on_ship_moved,
    .on_tick = scheduler_ops_noop_on_tick
};

const scheduler_ops_t* scheduler_sjf_get_ops(void) {
    return &g_scheduler_sjf_ops;
}