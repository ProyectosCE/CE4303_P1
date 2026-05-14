#ifndef UL_THREAD_BACKEND_H
#define UL_THREAD_BACKEND_H

#include "ul_thread.h"

#ifdef __cplusplus
extern "C" {
#endif

int ul_thread_backend_create(
    ul_thread_t* thread,
    const char* name,
    int stack_size,
    int priority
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