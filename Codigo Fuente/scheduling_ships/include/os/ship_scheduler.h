#ifndef OS_SHIP_SCHEDULER_H
#define OS_SHIP_SCHEDULER_H

#include "os/ship_thread.h"
#include "os/flow_control.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SHIP_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS 2
#define SHIP_MAX_PER_DIR 4
#define SHIP_MAX_TOTAL_WAITING (2 * SHIP_MAX_PER_DIR)

typedef enum {
    SHIP_SCHED_FIFO = 0,
    SHIP_SCHED_PRIORITY,
    SHIP_SCHED_SJF,
    SHIP_SCHED_SRTN,
    SHIP_SCHED_EDF,
    SHIP_SCHED_RR
} sched_policy_t;

typedef struct {
    int rr_quantum_ticks;
} scheduler_config_t;

typedef enum {
    SCHED_PREEMPT_NONE = 0,
    SCHED_PREEMPT_PATROL,
    SCHED_PREEMPT_PRIORITY,
    SCHED_PREEMPT_SRTN,
    SCHED_PREEMPT_EDF,
    SCHED_PREEMPT_RR_QUANTUM
} scheduler_preempt_reason_t;

void ship_scheduler_init(
    sched_policy_t policy,
    const scheduler_config_t* config
);

sched_policy_t ship_scheduler_get_policy(void);

int ship_scheduler_add(ship_thread_t* ship_thread);

int ship_scheduler_submit(
    ship_thread_t* ship_thread,
    int now_ticks,
    ship_thread_t* running
);

ship_thread_t* ship_scheduler_peek_best(
    flow_control_t* flow,
    int now_ticks
);

ship_thread_t* ship_scheduler_select_next(
    flow_control_t* flow,
    int now_ticks
);

void ship_scheduler_on_dispatch(ship_thread_t* ship_thread);

scheduler_preempt_reason_t ship_scheduler_check_preemption(
    flow_control_t* flow,
    int now_ticks,
    ship_thread_t* running
);

scheduler_preempt_reason_t ship_scheduler_tick(ship_thread_t* running);

void ship_scheduler_update_leds(void);

#if defined(ARDUINO)
void ship_scheduler_wake_running(ship_thread_t* running);
#endif

int ship_scheduler_left_waiting(void);
int ship_scheduler_right_waiting(void);

const char* scheduler_preempt_reason_to_str_es(
    scheduler_preempt_reason_t reason
);

#ifdef __cplusplus
}
#endif

#endif