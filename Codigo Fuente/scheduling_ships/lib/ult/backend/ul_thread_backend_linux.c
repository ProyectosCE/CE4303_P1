#include "ul_thread_backend.h"

#if !defined(ARDUINO)

#include <time.h>

int ul_thread_backend_create(
    ul_thread_t* thread,
    const char* name,
    int stack_size,
    int priority
) {
    (void)name;
    (void)stack_size;
    (void)priority;

    if (thread == 0) return 0;

    thread->backend_handle = 0;
    return 1;
}

void ul_thread_backend_wake(ul_thread_t* thread) {
    if (thread == 0 || thread->entry == 0) return;

    thread->entry(thread->arg);
}

void ul_thread_backend_sleep_until_wake(void) {
}

void ul_thread_backend_delete(ul_thread_t* thread) {
    if (thread == 0) return;
    thread->backend_handle = 0;
}

void ul_thread_backend_yield(void) {
}

unsigned long ul_thread_backend_now_ticks(void) {
    return (unsigned long)clock();
}

#endif