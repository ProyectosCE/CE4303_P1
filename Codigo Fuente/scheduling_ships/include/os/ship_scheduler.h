typedef enum {
typedef struct {
typedef enum {
sched_policy_t ship_scheduler_get_policy(void);
scheduler_preempt_reason_t ship_scheduler_check_preemption(
scheduler_preempt_reason_t ship_scheduler_tick(

/**
 * @file ship_scheduler.h
 * @brief Planificador (scheduler) de barcos y sus políticas.
 *
 * Define las políticas de planificación, configuración y funciones para gestionar la cola de barcos.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef OS_SHIP_SCHEDULER_H
#define OS_SHIP_SCHEDULER_H

#include "os/ship_thread.h"
#include "os/flow_control.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @def SHIP_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS
 * @brief Quantum por defecto para Round Robin (en ticks).
 */
#define SHIP_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS 2

/**
 * @def SHIP_MAX_PER_DIR
 * @brief Máximo de barcos por dirección en espera.
 */
#define SHIP_MAX_PER_DIR 20

/**
 * @def SHIP_MAX_TOTAL_WAITING
 * @brief Máximo total de barcos en espera.
 */
#define SHIP_MAX_TOTAL_WAITING (2 * SHIP_MAX_PER_DIR)

/**
 * @enum sched_policy_t
 * @brief Políticas de planificación disponibles.
 */
typedef enum {
    SHIP_SCHED_FIFO = 0,    /**< FIFO: primero en entrar, primero en salir. */
    SHIP_SCHED_PRIORITY,    /**< Por prioridad. */
    SHIP_SCHED_SJF,         /**< Shortest Job First. */
    SHIP_SCHED_SRTN,        /**< Shortest Remaining Time Next. */
    SHIP_SCHED_EDF,         /**< Earliest Deadline First. */
    SHIP_SCHED_RR           /**< Round Robin. */
} sched_policy_t;

/**
 * @struct scheduler_config_t
 * @brief Configuración específica del scheduler.
 */
typedef struct {
    int rr_quantum_ticks; /**< Quantum para Round Robin. */
} scheduler_config_t;

/**
 * @enum scheduler_preempt_reason_t
 * @brief Razones de desalojo (preemption) en el scheduler.
 */
typedef enum {
    SCHED_PREEMPT_NONE = 0,      /**< Sin desalojo. */
    SCHED_PREEMPT_PATROL,        /**< Por patrulla. */
    SCHED_PREEMPT_PRIORITY,      /**< Por prioridad. */
    SCHED_PREEMPT_SRTN,          /**< Por SRTN. */
    SCHED_PREEMPT_EDF,           /**< Por EDF. */
    SCHED_PREEMPT_RR_QUANTUM     /**< Por quantum de RR. */
} scheduler_preempt_reason_t;

/**
 * @brief Inicializa el scheduler con la política y configuración dadas.
 * @param policy Política de planificación.
 * @param config Configuración específica del scheduler.
 */
void ship_scheduler_init(
    sched_policy_t policy,
    const scheduler_config_t* config
);

/**
 * @brief Obtiene la política de planificación actual.
 * @return Política activa.
 */
sched_policy_t ship_scheduler_get_policy(void);

/**
 * @brief Agrega un barco a la cola de espera.
 * @param ship_thread Puntero al barco.
 * @return 1 si se agregó, 0 si no.
 */
int ship_scheduler_add(
    ship_thread_t* ship_thread
);

/**
 * @brief Envía un barco al scheduler en el instante dado.
 * @param ship_thread Puntero al barco.
 * @param now_ticks Tick actual.
 * @param running Barco actualmente en ejecución.
 * @return 1 si se aceptó, 0 si no.
 */
int ship_scheduler_submit(
    ship_thread_t* ship_thread,
    int now_ticks,
    ship_thread_t* running
);

/**
 * @brief Devuelve la cantidad de barcos esperando en la cola izquierda.
 * @return Número de barcos esperando.
 */
int ship_scheduler_left_waiting(void);

/**
 * @brief Devuelve la cantidad de barcos esperando en la cola derecha.
 * @return Número de barcos esperando.
 */
int ship_scheduler_right_waiting(void);

/**
 * @brief Selecciona la dirección permitida por flow_control según barcos esperando.
 * @param flow Puntero al control de flujo.
 * @param now_ticks Tick actual.
 * @return Dirección seleccionada.
 */
int ship_scheduler_select_direction(
    flow_control_t* flow,
    int now_ticks
);

/**
 * @brief Mira el próximo barco de una dirección sin desencolar.
 * @param dir Dirección a consultar.
 * @return Puntero al barco, o NULL si no hay.
 */
ship_thread_t* ship_scheduler_peek_next_in_direction(
    int dir
);

/**
 * @brief Saca realmente el próximo barco de la cola indicada.
 * @param dir Dirección a desencolar.
 * @return Puntero al barco, o NULL si no hay.
 */
ship_thread_t* ship_scheduler_take_next_in_direction(
    int dir
);

/**
 * @brief Notifica que un barco fue despachado.
 * @param ship_thread Puntero al barco despachado.
 */
void ship_scheduler_on_dispatch(
    ship_thread_t* ship_thread
);

/**
 * @brief Despierta un barco activo (preemptivo).
 * @param ship_thread Puntero al barco.
 */
void ship_scheduler_wake_ship(
    ship_thread_t* ship_thread
);

/**
 * @brief Wrapper temporal para no romper código viejo.
 * @param running Barco actualmente en ejecución.
 */
void ship_scheduler_wake_running(
    ship_thread_t* running
);

/*
 * Funciones legacy.
 * Se pueden mantener mientras se termina el refactor,
 * pero el nuevo app_loop debería usar:
 * - ship_scheduler_select_direction()
 * - ship_scheduler_peek_next_in_direction()
 * - ship_scheduler_take_next_in_direction()
 */

/**
 * @brief Mira el mejor barco según la política (legacy).
 * @param flow Puntero al control de flujo.
 * @param now_ticks Tick actual.
 * @return Puntero al barco.
 */
ship_thread_t* ship_scheduler_peek_best(
    flow_control_t* flow,
    int now_ticks
);

/**
 * @brief Selecciona el siguiente barco según la política (legacy).
 * @param flow Puntero al control de flujo.
 * @param now_ticks Tick actual.
 * @return Puntero al barco.
 */
ship_thread_t* ship_scheduler_select_next(
    flow_control_t* flow,
    int now_ticks
);

/**
 * @brief Verifica si corresponde desalojo (preemption).
 * @param flow Puntero al control de flujo.
 * @param now_ticks Tick actual.
 * @param running Barco actualmente en ejecución.
 * @return Razón de desalojo.
 */
scheduler_preempt_reason_t ship_scheduler_check_preemption(
    flow_control_t* flow,
    int now_ticks,
    ship_thread_t* running
);

/**
 * @brief Realiza un tick del scheduler y verifica desalojo.
 * @param running Barco actualmente en ejecución.
 * @return Razón de desalojo.
 */
scheduler_preempt_reason_t ship_scheduler_tick(
    ship_thread_t* running
);

/**
 * @brief Actualiza los LEDs según el estado del scheduler.
 */
void ship_scheduler_update_leds(void);

/**
 * @brief Devuelve la razón de desalojo como string en español.
 * @param reason Razón de desalojo.
 * @return Cadena descriptiva.
 */
const char* scheduler_preempt_reason_to_str_es(
    scheduler_preempt_reason_t reason
);

#ifdef __cplusplus
}
#endif

#endif