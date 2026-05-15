#include "ul_thread_dispatcher.h"
#include "ul_thread_backend.h"

void ul_thread_dispatcher_init(ul_thread_dispatcher_t* dispatcher) {
    if (dispatcher == 0) return;

    dispatcher->current = 0;
}

ul_thread_t* ul_thread_dispatcher_current(
    const ul_thread_dispatcher_t* dispatcher
) {
    if (dispatcher == 0) return 0;

    return dispatcher->current;
}

int ul_thread_dispatcher_dispatch(
    ul_thread_dispatcher_t* dispatcher,
    ul_thread_t* thread
) {
    if (dispatcher == 0 || thread == 0) return 0;

    dispatcher->current = thread;
    ul_thread_set_state(thread, UL_THREAD_RUNNING);

    return 1;
}

ul_thread_t* ul_thread_dispatcher_preempt_current(
    ul_thread_dispatcher_t* dispatcher
) {
    if (dispatcher == 0 || dispatcher->current == 0) return 0;

    ul_thread_t* old = dispatcher->current;

    if (old->state != UL_THREAD_DONE) {
        ul_thread_set_state(old, UL_THREAD_READY);
    }

    dispatcher->current = 0;

    return old;
}

void ul_thread_dispatcher_clear_if_current(
    ul_thread_dispatcher_t* dispatcher,
    ul_thread_t* thread
) {
    if (dispatcher == 0 || thread == 0) return;

    if (dispatcher->current == thread) {
        dispatcher->current = 0;
    }
}

void ul_thread_dispatcher_finish_current(
    ul_thread_dispatcher_t* dispatcher
) {
    if (dispatcher == 0 || dispatcher->current == 0) return;

    ul_thread_set_state(dispatcher->current, UL_THREAD_DONE);
    dispatcher->current = 0;
}

void ul_thread_dispatcher_yield_current(void) {
    ul_thread_backend_yield();
}