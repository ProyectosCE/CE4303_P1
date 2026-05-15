#ifndef OS_SHIP_SCHEDULER_H
#define OS_SHIP_SCHEDULER_H

#include "os/ship_thread.h"
#include "os/flow_control.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SHIP_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS 2
#define SHIP_MAX_PER_DIR 20
#define SHIP_MAX_TOTAL_WAITING (2 * SHIP_MAX_PER_DIR)

typedef enum {
    SHIP_SCHED_FIFO = 0,
    SHIP_SCHED_PRIORITY,
    SHIP_SCHED_SJF,
    SHIP_SCHED_SRTN,
    SHIP_SCHED_EDF,
    SHIP_SCHED_RR
} sched_policy_t;

typedef struct {
    int rr_quantum_ticks;
} scheduler_config_t;

typedef enum {
    SCHED_PREEMPT_NONE = 0,
    SCHED_PREEMPT_PATROL,
    SCHED_PREEMPT_PRIORITY,
    SCHED_PREEMPT_SRTN,
    SCHED_PREEMPT_EDF,
    SCHED_PREEMPT_RR_QUANTUM
} scheduler_preempt_reason_t;

void ship_scheduler_init(
    sched_policy_t policy,
    const scheduler_config_t* config
);

sched_policy_t ship_scheduler_get_policy(void);

int ship_scheduler_add(
    ship_thread_t* ship_thread
);

int ship_scheduler_submit(
    ship_thread_t* ship_thread,
    int now_ticks,
    ship_thread_t* running
);

/*
 * Devuelven cantidad de barcos esperando, no solo 0/1.
 *
 * Cola izquierda:
 *   barcos DIR_LEFT_TO_RIGHT
 *
 * Cola derecha:
 *   barcos DIR_RIGHT_TO_LEFT
 */
int ship_scheduler_left_waiting(void);
int ship_scheduler_right_waiting(void);

/*
 * Selecciona la dirección permitida por flow_control
 * usando la cantidad actual de barcos en ambas colas.
 *
 * No desencola ningún barco.
 */
int ship_scheduler_select_direction(
    flow_control_t* flow,
    int now_ticks
);

/*
 * Mira el próximo barco de una dirección sin sacarlo de la cola.
 * Sirve para verificar canal_can_accept() antes de desencolar.
 */
ship_thread_t* ship_scheduler_peek_next_in_direction(
    int dir
);

/*
 * Saca realmente el próximo barco de la cola indicada.
 * Debe llamarse solo después de verificar que el canal puede aceptarlo.
 */
ship_thread_t* ship_scheduler_take_next_in_direction(
    int dir
);

void ship_scheduler_on_dispatch(
    ship_thread_t* ship_thread
);

/*
 * Despierta un barco activo.
 * Reemplaza conceptualmente a ship_scheduler_wake_running().
 */
void ship_scheduler_wake_ship(
    ship_thread_t* ship_thread
);

/*
 * Wrapper temporal para no romper código viejo.
 */
void ship_scheduler_wake_running(
    ship_thread_t* running
);

/*
 * Funciones legacy.
 * Se pueden mantener mientras se termina el refactor,
 * pero el nuevo app_loop debería usar:
 *
 * - ship_scheduler_select_direction()
 * - ship_scheduler_peek_next_in_direction()
 * - ship_scheduler_take_next_in_direction()
 */
ship_thread_t* ship_scheduler_peek_best(
    flow_control_t* flow,
    int now_ticks
);

ship_thread_t* ship_scheduler_select_next(
    flow_control_t* flow,
    int now_ticks
);

scheduler_preempt_reason_t ship_scheduler_check_preemption(
    flow_control_t* flow,
    int now_ticks,
    ship_thread_t* running
);

scheduler_preempt_reason_t ship_scheduler_tick(
    ship_thread_t* running
);

void ship_scheduler_update_leds(void);

const char* scheduler_preempt_reason_to_str_es(
    scheduler_preempt_reason_t reason
);

#ifdef __cplusplus
}
#endif

#endif