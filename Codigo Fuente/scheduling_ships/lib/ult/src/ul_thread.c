#include "ul_thread.h"

/**
 * @file ul_thread.c
 * @brief Implementación de utilidades básicas para `ul_thread_t`.
 * @ingroup ult
 */

void ul_thread_init(
    ul_thread_t* thread,
    int tid,
    int priority,
    int service_time
) {
    if (thread == 0) return;

    thread->tid = tid;
    thread->priority = priority;

    thread->arrival_time = 0;
    thread->service_time = service_time;
    thread->remaining_time = service_time;

    thread->deadline = 0;
    thread->wcet_ticks = service_time;
    thread->period_ticks = 0;
    thread->abs_deadline = 0;

    thread->quantum = 0;

    thread->state = UL_THREAD_WAITING;

    thread->entry = 0;
    thread->arg = 0;

    thread->user_data = 0;
    thread->backend_handle = 0;
}

void ul_thread_set_state(ul_thread_t* thread, ul_thread_state_t state) {
    if (thread == 0) return;
    thread->state = state;
}

int ul_thread_is_done(const ul_thread_t* thread) {
    if (thread == 0) return 0;
    return thread->state == UL_THREAD_DONE;
}