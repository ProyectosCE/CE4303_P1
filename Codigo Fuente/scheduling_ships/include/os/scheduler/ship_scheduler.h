#ifndef OS_SHIP_SCHEDULER_H
#define OS_SHIP_SCHEDULER_H

#include "os/canal.h"
#include "os/flow_control.h"
#include "os/ship_queue.h"
#include "os/ship_task.h"
#include "os/scheduler/scheduler_ops.h"
#include "ul_thread_scheduler.h"



typedef struct ship_scheduler {
    int current_tick;
    int next_ship_id;

    scheduler_kind_t kind;
    int preemptive;
    int rr_quantum_ticks;

    ul_thread_scheduler_t policy_engine;

    ship_queue_t all_ships;
    ship_queue_t waiting_arrival_queue;
    ship_queue_t ready_left_queue;
    ship_queue_t ready_right_queue;

    canal_t canal;
    flow_control_t flow_control;

    const scheduler_ops_t* ops;

    int total_ships;
    int completed_ships;

    int intrusion_active;
    int intrusion_abort_count;

} ship_scheduler_t;

int ship_scheduler_init(
    ship_scheduler_t* scheduler,
    scheduler_kind_t kind,
    const scheduler_ops_t* ops,
    int rr_quantum_ticks,
    int canal_position_count,
    int canal_max_active_ships,
    flow_policy_t flow_policy,
    int equidad_w,
    int letrero_time_ticks,
    ship_direction_t initial_flow_direction
);

void ship_scheduler_destroy(ship_scheduler_t* scheduler);

int ship_scheduler_add_ship_from_spec(
    ship_scheduler_t* scheduler,
    const ship_spec_t* spec
);

int ship_scheduler_tick(ship_scheduler_t* scheduler);
int ship_scheduler_run(ship_scheduler_t* scheduler, int max_ticks);

int ship_scheduler_is_done(const ship_scheduler_t* scheduler);

ship_queue_t* ship_scheduler_get_ready_queue_for_direction(
    ship_scheduler_t* scheduler,
    ship_direction_t direction
);

int ship_scheduler_generate_ship_id(ship_scheduler_t* scheduler);

void ship_scheduler_set_intrusion_active(
    ship_scheduler_t* scheduler,
    int active
);

void ship_scheduler_clear_for_shutdown(
    ship_scheduler_t* scheduler
);

#endif