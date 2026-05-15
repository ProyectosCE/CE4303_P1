#ifndef UL_THREAD_DISPATCHER_H
#define UL_THREAD_DISPATCHER_H

#include "ul_thread.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    ul_thread_t* current;
} ul_thread_dispatcher_t;

void ul_thread_dispatcher_init(ul_thread_dispatcher_t* dispatcher);

ul_thread_t* ul_thread_dispatcher_current(
    const ul_thread_dispatcher_t* dispatcher
);

int ul_thread_dispatcher_dispatch(
    ul_thread_dispatcher_t* dispatcher,
    ul_thread_t* thread
);

ul_thread_t* ul_thread_dispatcher_preempt_current(
    ul_thread_dispatcher_t* dispatcher
);

void ul_thread_dispatcher_clear_if_current(
    ul_thread_dispatcher_t* dispatcher,
    ul_thread_t* thread
);

void ul_thread_dispatcher_finish_current(
    ul_thread_dispatcher_t* dispatcher
);

void ul_thread_dispatcher_yield_current(void);

#ifdef __cplusplus
}
#endif

#endif