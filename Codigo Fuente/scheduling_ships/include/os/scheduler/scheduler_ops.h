#ifndef OS_SCHEDULER_OPS_H
#define OS_SCHEDULER_OPS_H

#include "os/ship.h"
#include "os/ship_queue.h"
#include "os/scheduler/scheduler_types.h"

struct ship_scheduler;

typedef ship_t* (*scheduler_select_next_fn)(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

typedef int (*scheduler_should_preempt_fn)(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

typedef ship_t* (*scheduler_choose_preemption_victim_fn)(
    struct ship_scheduler* scheduler
);

typedef void (*scheduler_on_ship_admitted_fn)(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

typedef void (*scheduler_on_ship_moved_fn)(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

typedef void (*scheduler_on_quantum_expired_fn)(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

typedef void (*scheduler_on_tick_fn)(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

typedef struct {
    const char* name;

    scheduler_kind_t kind;
    int preemptive;

    scheduler_select_next_fn select_next;

    scheduler_should_preempt_fn should_preempt;
    scheduler_choose_preemption_victim_fn choose_preemption_victim;

    scheduler_on_ship_admitted_fn on_ship_admitted;
    scheduler_on_ship_moved_fn on_ship_moved;
    scheduler_on_quantum_expired_fn on_quantum_expired;

    scheduler_on_tick_fn on_tick;
} scheduler_ops_t;

/*
 * Comparadores genéricos para ship_queue_peek_best()
 * y ship_queue_remove_best().
 *
 * Retornan 1 si candidate es mejor que current_best.
 */
int scheduler_ops_better_by_priority(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

int scheduler_ops_better_by_service_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

int scheduler_ops_better_by_remaining_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

int scheduler_ops_better_by_earliest_deadline(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

/*
 * Selectores comunes.
 */
ship_t* scheduler_ops_select_by_fifo(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

ship_t* scheduler_ops_select_by_priority(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

ship_t* scheduler_ops_select_by_srtn(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

ship_t* scheduler_ops_select_by_edf(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

/*
 * Predicados comunes de preempción.
 */
int scheduler_ops_should_preempt_rr(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

int scheduler_ops_should_preempt_srtn(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

int scheduler_ops_should_preempt_edf(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

/*
 * Callbacks vacíos útiles para schedulers que no requieren
 * comportamiento especial.
 */
void scheduler_ops_noop_on_ship_admitted(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

void scheduler_ops_noop_on_ship_moved(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

void scheduler_ops_noop_on_quantum_expired(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

void scheduler_ops_noop_on_tick(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

int scheduler_ops_estimated_total_ticks(
    const ship_t* ship
);

int scheduler_ops_estimated_remaining_ticks(
    const ship_t* ship
);


ship_t* scheduler_ops_select_by_sjf(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

int scheduler_ops_estimated_remaining_ticks(
    const ship_t* ship
);

int scheduler_ops_better_by_estimated_remaining_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

ship_t* scheduler_ops_select_by_srtn(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

int scheduler_ops_should_preempt_srtn(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

#endif