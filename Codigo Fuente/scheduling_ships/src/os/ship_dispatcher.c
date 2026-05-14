#include "os/ship_dispatcher.h"

#include "os/ship_scheduler.h"


#include <ul_thread_dispatcher.h>

static ul_thread_dispatcher_t g_ship_dispatcher;

void ship_dispatcher_init(void) {
    ul_thread_dispatcher_init(&g_ship_dispatcher);
}

void ship_dispatcher_dispatch_to_canal(
    canal_t* canal,
    ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return;

    if (!canal_try_enter(canal, pcb)) {
        (void)ship_scheduler_add(pcb);
        return;
    }

    (void)ul_thread_dispatcher_dispatch(
        &g_ship_dispatcher,
        &pcb->thread
    );

    ship_scheduler_on_dispatch(pcb);

    if (!canal_can_advance(canal, pcb) && pcb->thread.remaining_time > 0) {
        ship_thread_t* blocked = canal_remove_current(canal);

        if (blocked != 0) {
            ul_thread_dispatcher_clear_if_current(
                &g_ship_dispatcher,
                &blocked->thread
            );

            (void)ship_scheduler_add(blocked);
        }
    }
}

void ship_dispatcher_context_switch(
    canal_t* canal,
    int now_ticks
) {
    if (canal == 0) return;

    ship_thread_t* old = canal_remove_current(canal);

    if (old != 0) {
        ul_thread_dispatcher_clear_if_current(
            &g_ship_dispatcher,
            &old->thread
        );

        (void)ship_scheduler_add(old);
    }

    for (int attempts = 0; attempts < SHIP_MAX_TOTAL_WAITING; attempts++) {
        ship_thread_t* next = ship_scheduler_select_next(
            &canal->flow,
            now_ticks
        );

        if (next == 0) {
            break;
        }

        ship_dispatcher_dispatch_to_canal(canal, next);

        if (!canal_is_free(canal) && canal->running != 0) {
            break;
        }
    }
}

void ship_dispatcher_on_finished(
    ship_thread_t* pcb
) {
    if (pcb == 0) return;

    ul_thread_dispatcher_clear_if_current(
        &g_ship_dispatcher,
        &pcb->thread
    );
}