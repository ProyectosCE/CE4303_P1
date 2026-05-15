#ifndef OS_SHIP_THREAD_H
#define OS_SHIP_THREAD_H

#include "os/ship.h"

#include <ul_thread.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SHIP_TASK_STACK_BYTES
#define SHIP_TASK_STACK_BYTES 4096
#endif

#if defined(ARDUINO)
#define SHIP_TASK_STACK_WORDS \
    ((SHIP_TASK_STACK_BYTES + sizeof(StackType_t) - 1) / sizeof(StackType_t))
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
    StaticTask_t task_tcb;
    StackType_t task_stack[SHIP_TASK_STACK_WORDS];
    int core_id;
#endif
} ship_thread_t;

ship_thread_t ship_thread_create(
    const ship_t* ship,
    int arrival_time_ticks,
    int deadline_ticks
);


void ship_thread_init_from_ship(
    ship_thread_t* st,
    const ship_t* ship,
    int arrival_time_ticks,
    int deadline_ticks
);

void ship_task(void* arg);

#ifdef __cplusplus
}
#endif

#endif