#ifndef OS_SHIP_DISPATCHER_H
#define OS_SHIP_DISPATCHER_H

#include "os/canal.h"
#include "os/ship_thread.h"

#ifdef __cplusplus
extern "C" {
#endif

void ship_dispatcher_init(void);


// CONTROL DE PATRULLAS
int ship_scheduler_has_patrol_waiting(void);

int ship_scheduler_has_patrol_waiting_in_direction(
    int dir
);

int ship_scheduler_select_patrol_direction(void);
// FIN CONTROL DE PATRULLAS

void ship_dispatcher_dispatch_to_canal(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks
);

void ship_dispatcher_on_finished(
    ship_thread_t* pcb
);

#ifdef __cplusplus
}
#endif

#endif