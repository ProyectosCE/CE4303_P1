#ifndef OS_SHIP_SCHEDULER_FACTORY_H
#define OS_SHIP_SCHEDULER_FACTORY_H

#include "os/app_config.h"
#include "os/scheduler/ship_scheduler.h"

int ship_scheduler_factory_init_from_config(
    ship_scheduler_t* scheduler,
    const app_config_t* config
);

#endif