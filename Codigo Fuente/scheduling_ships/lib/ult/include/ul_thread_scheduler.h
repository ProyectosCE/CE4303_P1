#ifndef UL_THREAD_SCHEDULER_H
#define UL_THREAD_SCHEDULER_H

#include "ul_thread.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UL_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS 2
#define UL_SCHED_EDF_UTIL_SCALE_PPM 1000000u

typedef enum {
    UL_SCHED_FIFO = 0,
    UL_SCHED_PRIORITY,
    UL_SCHED_SJF,
    UL_SCHED_SRTN,
    UL_SCHED_EDF,
    UL_SCHED_RR
} ul_sched_policy_t;

typedef enum {
    UL_PREEMPT_NONE = 0,
    UL_PREEMPT_PRIORITY,
    UL_PREEMPT_SRTN,
    UL_PREEMPT_EDF,
    UL_PREEMPT_RR_QUANTUM
} ul_sched_preempt_reason_t;

typedef struct {
    int rr_quantum_ticks;
} ul_sched_config_t;

typedef struct {
    ul_sched_policy_t policy;
    ul_sched_config_t config;
} ul_thread_scheduler_t;

void ul_thread_scheduler_init(
    ul_thread_scheduler_t* scheduler,
    ul_sched_policy_t policy,
    const ul_sched_config_t* config
);

int ul_thread_scheduler_is_better(
    const ul_thread_scheduler_t* scheduler,
    const ul_thread_t* a,
    const ul_thread_t* b
);

void ul_thread_scheduler_on_dispatch(
    const ul_thread_scheduler_t* scheduler,
    ul_thread_t* thread
);

ul_sched_preempt_reason_t ul_thread_scheduler_check_preemption(
    const ul_thread_scheduler_t* scheduler,
    const ul_thread_t* running,
    const ul_thread_t* best_ready
);

ul_sched_preempt_reason_t ul_thread_scheduler_tick(
    const ul_thread_scheduler_t* scheduler,
    ul_thread_t* running
);

int ul_thread_scheduler_wcet_ticks(const ul_thread_t* thread);
int ul_thread_scheduler_period_ticks(const ul_thread_t* thread);

unsigned int ul_thread_scheduler_edf_util_term_ppm(
    int wcet_ticks,
    int period_ticks
);

#ifdef __cplusplus
}
#endif

#endif