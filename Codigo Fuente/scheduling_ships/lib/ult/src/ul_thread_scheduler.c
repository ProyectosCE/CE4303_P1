#include "ul_thread_scheduler.h"

static int rr_quantum_ticks(const ul_thread_scheduler_t* scheduler) {
    if (scheduler == 0) return UL_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;

    if (scheduler->config.rr_quantum_ticks > 0) {
        return scheduler->config.rr_quantum_ticks;
    }

    return UL_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;
}

void ul_thread_scheduler_init(
    ul_thread_scheduler_t* scheduler,
    ul_sched_policy_t policy,
    const ul_sched_config_t* config
) {
    if (scheduler == 0) return;

    scheduler->policy = policy;
    scheduler->config.rr_quantum_ticks = UL_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;

    if (config != 0) {
        scheduler->config = *config;

        if (scheduler->config.rr_quantum_ticks <= 0) {
            scheduler->config.rr_quantum_ticks =
                UL_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;
        }
    }
}

int ul_thread_scheduler_is_better(
    const ul_thread_scheduler_t* scheduler,
    const ul_thread_t* a,
    const ul_thread_t* b
) {
    if (a == 0) return 0;
    if (b == 0) return 1;

    if (scheduler == 0) {
        return 0;
    }

    switch (scheduler->policy) {
        case UL_SCHED_PRIORITY:
            return a->priority > b->priority;

        case UL_SCHED_SJF:
        case UL_SCHED_SRTN:
            return a->remaining_time < b->remaining_time;

        case UL_SCHED_EDF:
            return a->abs_deadline < b->abs_deadline;

        case UL_SCHED_FIFO:
        case UL_SCHED_RR:
        default:
            return 0;
    }
}

void ul_thread_scheduler_on_dispatch(
    const ul_thread_scheduler_t* scheduler,
    ul_thread_t* thread
) {
    if (scheduler == 0 || thread == 0) return;

    if (scheduler->policy == UL_SCHED_RR) {
        thread->quantum = rr_quantum_ticks(scheduler);
    } else {
        thread->quantum = 0;
    }
}

ul_sched_preempt_reason_t ul_thread_scheduler_check_preemption(
    const ul_thread_scheduler_t* scheduler,
    const ul_thread_t* running,
    const ul_thread_t* best_ready
) {
    if (scheduler == 0 || running == 0 || best_ready == 0) {
        return UL_PREEMPT_NONE;
    }

    switch (scheduler->policy) {
        case UL_SCHED_PRIORITY:
            return (best_ready->priority > running->priority)
                ? UL_PREEMPT_PRIORITY
                : UL_PREEMPT_NONE;

        case UL_SCHED_SRTN:
            return (best_ready->remaining_time < running->remaining_time)
                ? UL_PREEMPT_SRTN
                : UL_PREEMPT_NONE;

        case UL_SCHED_EDF:
            return (best_ready->abs_deadline < running->abs_deadline)
                ? UL_PREEMPT_EDF
                : UL_PREEMPT_NONE;

        case UL_SCHED_FIFO:
        case UL_SCHED_SJF:
        case UL_SCHED_RR:
        default:
            return UL_PREEMPT_NONE;
    }
}

ul_sched_preempt_reason_t ul_thread_scheduler_tick(
    const ul_thread_scheduler_t* scheduler,
    ul_thread_t* running
) {
    if (scheduler == 0 || running == 0) return UL_PREEMPT_NONE;

    if (scheduler->policy != UL_SCHED_RR) {
        return UL_PREEMPT_NONE;
    }

    if (running->quantum > 0) {
        running->quantum--;
    }

    if (running->quantum == 0) {
        return UL_PREEMPT_RR_QUANTUM;
    }

    return UL_PREEMPT_NONE;
}

int ul_thread_scheduler_wcet_ticks(const ul_thread_t* thread) {
    if (thread == 0) return 0;

    if (thread->wcet_ticks > 0) {
        return thread->wcet_ticks;
    }

    return thread->service_time;
}

int ul_thread_scheduler_period_ticks(const ul_thread_t* thread) {
    if (thread == 0) return 0;

    if (thread->period_ticks > 0) {
        return thread->period_ticks;
    }

    return thread->deadline;
}

unsigned int ul_thread_scheduler_edf_util_term_ppm(
    int wcet_ticks,
    int period_ticks
) {
    if (wcet_ticks <= 0) return 0;

    if (period_ticks <= 0) {
        return UL_SCHED_EDF_UTIL_SCALE_PPM + 1u;
    }

    unsigned long long num =
        (unsigned long long)wcet_ticks *
        (unsigned long long)UL_SCHED_EDF_UTIL_SCALE_PPM;

    return (unsigned int)(
        (num + (unsigned long long)period_ticks - 1ull) /
        (unsigned long long)period_ticks
    );
}