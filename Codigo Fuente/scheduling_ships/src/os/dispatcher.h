#ifndef DISPATCHER_H
#define DISPATCHER_H

#include "canal.h"
#include "scheduler.h"

void dispatcher_dispatch_to_canal(canal_t* canal, pcb_t* pcb, sched_policy_t policy);
void dispatcher_context_switch(canal_t* canal, sched_policy_t policy);

#endif
