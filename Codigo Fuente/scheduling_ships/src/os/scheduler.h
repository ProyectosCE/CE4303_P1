#ifndef OS_SCHEDULER_H
#define OS_SCHEDULER_H

#include "os/ship_scheduler.h"

#define scheduler_init              ship_scheduler_init
#define scheduler_get_policy        ship_scheduler_get_policy
#define scheduler_add               ship_scheduler_add
#define scheduler_submit            ship_scheduler_submit
#define scheduler_peek_best         ship_scheduler_peek_best
#define scheduler_select_next       ship_scheduler_select_next
#define scheduler_on_dispatch       ship_scheduler_on_dispatch
#define scheduler_check_preemption  ship_scheduler_check_preemption
#define scheduler_tick              ship_scheduler_tick
#define scheduler_update_leds       ship_scheduler_update_leds

#if defined(ARDUINO)
#define scheduler_wake_running      ship_scheduler_wake_running
#endif

#endif