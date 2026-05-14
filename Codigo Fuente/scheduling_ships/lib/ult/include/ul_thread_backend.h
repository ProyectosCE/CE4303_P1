#ifndef UL_THREAD_BACKEND_H
#define UL_THREAD_BACKEND_H

#include "ul_thread.h"

#ifdef __cplusplus
extern "C" {
#endif

int ul_thread_backend_create_static_pinned(
    ul_thread_t* thread,
    const char* name,
    unsigned int stack_bytes,
    int priority,
    int core_id,
    void* stack_buffer,
    void* task_buffer
);

void ul_thread_backend_wake(ul_thread_t* thread);
void ul_thread_backend_sleep_until_wake(void);
void ul_thread_backend_delete(ul_thread_t* thread);
void ul_thread_backend_yield(void);

unsigned long ul_thread_backend_now_ticks(void);

#ifdef __cplusplus
}
#endif

#endif