#include "os/scheduler/nonpreemptive/scheduler_fcfs.h"

static const scheduler_ops_t g_scheduler_fcfs_ops = {
    .name = "FCFS",
    .kind = SCHEDULER_FCFS,
    .preemptive = 0,
    .select_next = scheduler_ops_select_by_fifo,
    .should_preempt = 0,
    .choose_preemption_victim = 0,
    .on_ship_admitted = scheduler_ops_noop_on_ship_admitted,
    .on_ship_moved = scheduler_ops_noop_on_ship_moved,
    .on_tick = scheduler_ops_noop_on_tick
};

const scheduler_ops_t* scheduler_fcfs_get_ops(void) {
    return &g_scheduler_fcfs_ops;
}