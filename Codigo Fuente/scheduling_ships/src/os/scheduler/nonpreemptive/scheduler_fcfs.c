#include "os/scheduler/nonpreemptive/scheduler_fcfs.h"

static const scheduler_ops_t g_scheduler_fcfs_ops = {
    "FCFS",
    SCHEDULER_FCFS,
    0,
    scheduler_ops_select_by_fifo,
    0,
    0,
    scheduler_ops_noop_on_ship_admitted,
    scheduler_ops_noop_on_ship_moved,
    scheduler_ops_noop_on_quantum_expired
};

const scheduler_ops_t* scheduler_fcfs_get_ops(void) {
    return &g_scheduler_fcfs_ops;
}