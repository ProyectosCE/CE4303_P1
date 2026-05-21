/**
 * @file scheduler_ops.h
 * @brief Operaciones, callbacks y funciones auxiliares de los algoritmos de planificación.
 */

#ifndef OS_SCHEDULER_OPS_H
#define OS_SCHEDULER_OPS_H

#include "os/ship.h"
#include "os/ship_queue.h"
#include "os/scheduler/scheduler_types.h"

/**
 * @brief Declaración adelantada de la estructura principal del planificador.
 */
struct ship_scheduler;

/**
 * @brief Selecciona el siguiente barco a ejecutar desde una cola de listos.
 */
typedef ship_t* (*scheduler_select_next_fn)(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

/**
 * @brief Determina si un barco candidato debe expulsar al barco activo.
 */
typedef int (*scheduler_should_preempt_fn)(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

/**
 * @brief Elige el barco víctima cuando se requiere resolver una expulsión.
 */
typedef ship_t* (*scheduler_choose_preemption_victim_fn)(
    struct ship_scheduler* scheduler
);

/**
 * @brief Notificación invocada cuando un barco es admitido al sistema.
 */
typedef void (*scheduler_on_ship_admitted_fn)(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

/**
 * @brief Notificación invocada cuando un barco cambia de estado o de cola.
 */
typedef void (*scheduler_on_ship_moved_fn)(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

/**
 * @brief Notificación invocada cuando expira el quantum en algoritmos preemptivos.
 */
typedef void (*scheduler_on_quantum_expired_fn)(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

/**
 * @brief Notificación ejecutada en cada tick para tareas periódicas del planificador.
 */
typedef void (*scheduler_on_tick_fn)(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

/**
 * @brief Conjunto de operaciones específicas que caracterizan un algoritmo de planificación.
 */
typedef struct {
    const char* name; /**< Nombre descriptivo del algoritmo. */

    scheduler_kind_t kind; /**< Identificador del tipo de planificador. */
    int preemptive; /**< Indica si el algoritmo es expulsivo. */

    scheduler_select_next_fn select_next; /**< Selecciona el siguiente barco a ejecutar. */

    scheduler_should_preempt_fn should_preempt; /**< Evalúa si corresponde expulsar al barco activo. */
    scheduler_choose_preemption_victim_fn choose_preemption_victim; /**< Selecciona la víctima de expulsión. */

    scheduler_on_ship_admitted_fn on_ship_admitted; /**< Callback al admitir un barco. */
    scheduler_on_ship_moved_fn on_ship_moved; /**< Callback al mover un barco entre colas o estados. */
    scheduler_on_quantum_expired_fn on_quantum_expired; /**< Callback al agotarse el quantum. */

    scheduler_on_tick_fn on_tick; /**< Callback ejecutado en cada tick de simulación. */
} scheduler_ops_t;

/**
 * @brief Compara dos barcos por prioridad para decidir cuál es mejor candidato.
 *
 * @param candidate Barco candidato a evaluar.
 * @param current_best Barco actualmente considerado como mejor opción.
 * @param ctx Contexto adicional opcional para la comparación.
 * @return int 1 si @p candidate supera a @p current_best, 0 en caso contrario.
 */
int scheduler_ops_better_by_priority(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

/**
 * @brief Compara dos barcos por tiempo de servicio acumulado.
 *
 * @param candidate Barco candidato a evaluar.
 * @param current_best Barco actualmente considerado como mejor opción.
 * @param ctx Contexto adicional opcional para la comparación.
 * @return int 1 si @p candidate supera a @p current_best, 0 en caso contrario.
 */
int scheduler_ops_better_by_service_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

/**
 * @brief Compara dos barcos por tiempo restante estimado de ejecución.
 *
 * @param candidate Barco candidato a evaluar.
 * @param current_best Barco actualmente considerado como mejor opción.
 * @param ctx Contexto adicional opcional para la comparación.
 * @return int 1 si @p candidate supera a @p current_best, 0 en caso contrario.
 */
int scheduler_ops_better_by_remaining_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

/**
 * @brief Compara dos barcos por la fecha límite absoluta más cercana.
 *
 * @param candidate Barco candidato a evaluar.
 * @param current_best Barco actualmente considerado como mejor opción.
 * @param ctx Contexto adicional opcional para la comparación.
 * @return int 1 si @p candidate supera a @p current_best, 0 en caso contrario.
 */
int scheduler_ops_better_by_earliest_deadline(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

/**
 * @brief Compara dos barcos por el tiempo total estimado de atención.
 *
 * @param candidate Barco candidato a evaluar.
 * @param current_best Barco actualmente considerado como mejor opción.
 * @param ctx Contexto adicional opcional para la comparación.
 * @return int 1 si @p candidate supera a @p current_best, 0 en caso contrario.
 */
int scheduler_ops_better_by_estimated_total_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

/**
 * @brief Compara dos barcos por el tiempo restante estimado de atención.
 *
 * @param candidate Barco candidato a evaluar.
 * @param current_best Barco actualmente considerado como mejor opción.
 * @param ctx Contexto adicional opcional para la comparación.
 * @return int 1 si @p candidate supera a @p current_best, 0 en caso contrario.
 */
int scheduler_ops_better_by_estimated_remaining_time(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

/**
 * @brief Selecciona el siguiente barco aplicando política FIFO.
 *
 * @param scheduler Planificador que invoca la selección.
 * @param ready_queue Cola de listos desde la cual seleccionar.
 * @return ship_t* Barco seleccionado o NULL si la cola está vacía.
 */
ship_t* scheduler_ops_select_by_fifo(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

/**
 * @brief Selecciona el siguiente barco aplicando política por prioridad.
 *
 * @param scheduler Planificador que invoca la selección.
 * @param ready_queue Cola de listos desde la cual seleccionar.
 * @return ship_t* Barco seleccionado o NULL si la cola está vacía.
 */
ship_t* scheduler_ops_select_by_priority(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

/**
 * @brief Selecciona el siguiente barco aplicando política SJF.
 *
 * @param scheduler Planificador que invoca la selección.
 * @param ready_queue Cola de listos desde la cual seleccionar.
 * @return ship_t* Barco seleccionado o NULL si la cola está vacía.
 */
ship_t* scheduler_ops_select_by_sjf(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

/**
 * @brief Selecciona el siguiente barco aplicando política SRTN.
 *
 * @param scheduler Planificador que invoca la selección.
 * @param ready_queue Cola de listos desde la cual seleccionar.
 * @return ship_t* Barco seleccionado o NULL si la cola está vacía.
 */
ship_t* scheduler_ops_select_by_srtn(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

/**
 * @brief Selecciona el siguiente barco aplicando política EDF.
 *
 * @param scheduler Planificador que invoca la selección.
 * @param ready_queue Cola de listos desde la cual seleccionar.
 * @return ship_t* Barco seleccionado o NULL si la cola está vacía.
 */
ship_t* scheduler_ops_select_by_edf(
    struct ship_scheduler* scheduler,
    ship_queue_t* ready_queue
);

/**
 * @brief Evalúa si debe producirse expulsión bajo Round Robin.
 *
 * @param scheduler Planificador que invoca la verificación.
 * @param active_ship Barco actualmente en ejecución.
 * @param ready_candidate Barco candidato listo para ejecutar.
 * @return int 1 si corresponde expulsión, 0 en caso contrario.
 */
int scheduler_ops_should_preempt_rr(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

/**
 * @brief Evalúa si debe producirse expulsión bajo SRTN.
 *
 * @param scheduler Planificador que invoca la verificación.
 * @param active_ship Barco actualmente en ejecución.
 * @param ready_candidate Barco candidato listo para ejecutar.
 * @return int 1 si corresponde expulsión, 0 en caso contrario.
 */
int scheduler_ops_should_preempt_srtn(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

/**
 * @brief Evalúa si debe producirse expulsión bajo EDF.
 *
 * @param scheduler Planificador que invoca la verificación.
 * @param active_ship Barco actualmente en ejecución.
 * @param ready_candidate Barco candidato listo para ejecutar.
 * @return int 1 si corresponde expulsión, 0 en caso contrario.
 */
int scheduler_ops_should_preempt_edf(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
);

/**
 * @brief Callback sin operación para la admisión de barcos.
 */
void scheduler_ops_noop_on_ship_admitted(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

/**
 * @brief Callback sin operación para el movimiento de barcos.
 */
void scheduler_ops_noop_on_ship_moved(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

/**
 * @brief Callback sin operación para el vencimiento del quantum.
 */
void scheduler_ops_noop_on_quantum_expired(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

/**
 * @brief Callback sin operación para el procesamiento por tick.
 */
void scheduler_ops_noop_on_tick(
    struct ship_scheduler* scheduler,
    ship_t* ship
);

/**
 * @brief Estima el tiempo total de atención de un barco.
 *
 * @param ship Barco a evaluar.
 * @return int Tiempo total estimado en ticks.
 */
int scheduler_ops_estimated_total_ticks(
    const ship_t* ship
);

/**
 * @brief Estima el tiempo restante de atención de un barco.
 *
 * @param ship Barco a evaluar.
 * @return int Tiempo restante estimado en ticks.
 */
int scheduler_ops_estimated_remaining_ticks(
    const ship_t* ship
);

#endif