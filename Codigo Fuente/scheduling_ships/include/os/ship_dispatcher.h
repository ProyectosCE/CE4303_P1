#ifndef OS_SHIP_DISPATCHER_H
#define OS_SHIP_DISPATCHER_H

#include "os/canal.h"
#include "os/pcb.h"

#ifdef __cplusplus
extern "C" {
#endif

void ship_dispatcher_init(void);

void ship_dispatcher_dispatch_to_canal(
    canal_t* canal,
    pcb_t* pcb
);

void ship_dispatcher_context_switch(
    canal_t* canal,
    int now_ticks
);

void ship_dispatcher_on_finished(
    pcb_t* pcb
);

#ifdef __cplusplus
}
#endif

#endif