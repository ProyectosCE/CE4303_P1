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



typedef enum {
    SHIP_EXEC_OUTSIDE = 0,
    SHIP_EXEC_READY,
    SHIP_EXEC_RUNNING,
    SHIP_EXEC_BLOCKED_POS,
    SHIP_EXEC_SUSPENDED,
    SHIP_EXEC_WAIT_RESTORE,
    SHIP_EXEC_DONE
} ship_exec_state_t;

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

ship_exec_state_t exec_state;

/*
 * Posición guardada para restauración.
 */
int saved_canal_pos;
int has_saved_position;

/*
 * Para RR apropiativo.
 */
int rr_quantum_remaining;

/*
 * Para métricas SJF/SRTN/EDF.
 */
int estimated_total_ticks;
int estimated_remaining_ticks;

/*
 * Para desempates FCFS internos.
 */
int execution_order;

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