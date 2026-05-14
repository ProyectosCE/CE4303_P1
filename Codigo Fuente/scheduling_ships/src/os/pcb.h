#ifndef PCB_H
#define PCB_H

#include "ship.h"
#include <ul_thread.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

typedef struct {
    ul_thread_t thread;

    ship_t ship;

    int canal_pos;
    void* canal_ctx;

    int last_move_result;
    int blocked_by_id;

#if defined(ARDUINO)
    TaskHandle_t task_handle;
#endif
} pcb_t;

#define remaining_time thread.remaining_time
#define state          thread.state
#define arrival_time   thread.arrival_time
#define deadline       thread.deadline
#define wcet_ticks     thread.wcet_ticks
#define period_ticks   thread.period_ticks
#define abs_deadline   thread.abs_deadline
#define quantum        thread.quantum

pcb_t pcb_create(const ship_t* ship, int arrival_time, int deadline);

#endif