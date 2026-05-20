#include "os/scheduler/nonpreemptive/scheduler_priority.h"

static const scheduler_ops_t g_scheduler_priority_ops = {
    "PRIORITY",
    SCHEDULER_PRIORITY,
    0,
    scheduler_ops_select_by_priority,
    0,
    0,
    scheduler_ops_noop_on_ship_admitted,
    scheduler_ops_noop_on_ship_moved,
    scheduler_ops_noop_on_quantum_expired
};

const scheduler_ops_t* scheduler_priority_get_ops(void) {
    return &g_scheduler_priority_ops;
}