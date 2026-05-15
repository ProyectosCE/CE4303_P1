#include "os/ship_dispatcher.h"

#include "os/ship_scheduler.h"


#include <ul_thread_dispatcher.h>

static ul_thread_dispatcher_t g_ship_dispatcher;

void ship_dispatcher_init(void) {
    ul_thread_dispatcher_init(&g_ship_dispatcher);
}


void ship_dispatcher_dispatch_to_canal(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks
) {
    if (canal == 0 || pcb == 0) return;

    int ok = 0;

    if (pcb->has_saved_position) {
        ok = canal_try_restore_ship(
            canal,
            pcb,
            now_ticks
        );
    } else {
        ok = canal_try_enter_new(
            canal,
            pcb,
            now_ticks
        );
    }

    if (!ok) {
        (void)ship_scheduler_add(pcb);
        return;
    }

    (void)ul_thread_dispatcher_dispatch(
        &g_ship_dispatcher,
        &pcb->thread
    );

    ship_scheduler_on_dispatch(pcb);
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