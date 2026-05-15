#ifndef UL_THREAD_H
#define UL_THREAD_H

/**
 * @file ul_thread.h
 * @brief Definiciones base del modelo de "hilo" (ULT) usado por el scheduler.
 *
 * Este módulo define la estructura de datos `ul_thread_t` y utilidades mínimas
 * (inicialización/estado) para que el resto del runtime (scheduler, dispatcher,
 * backend) pueda operar.
 *
 * @note Este proyecto usa `ul_thread_t` como unidad lógica de planificación.
 *       El campo `backend_handle` permite enlazar una representación en el SO
 *       subyacente (FreeRTOS/POSIX) cuando aplique.
 */

/**
 * @defgroup ult ULT (User-Level Threads)
 * @brief Runtime mínimo para planificar "hilos" a nivel de usuario.
 *
 * Incluye:
 * - Modelo de hilo (`ul_thread_t`)
 * - Políticas de planificación y preemption
 * - Cola circular auxiliar
 * - Dispatcher (selección del hilo actual)
 * - Backend (integración con FreeRTOS/POSIX)
 * - Sincronización (mutex global)
 */

/**
 * @brief Estados posibles de un `ul_thread_t`.
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    /** Hilo aún no listo para ejecutarse (p.ej., no ha llegado). */
    UL_THREAD_WAITING = 0,
    /** Hilo listo y elegible por el scheduler. */
    UL_THREAD_READY   = 1,
    /** Hilo actualmente despachado (en ejecución). */
    UL_THREAD_RUNNING = 2,
    /** Hilo finalizado; no debe volver a planificarse. */
    UL_THREAD_DONE    = 3
} ul_thread_state_t;

/**
 * @brief Firma de la función de entrada de un hilo ULT.
 * @param arg Puntero opaco provisto por el usuario.
 */
typedef void (*ul_thread_entry_fn)(void* arg);

/**
 * @brief Descripción de un hilo ULT y sus metadatos de planificación.
 *
 * Campos relevantes (según política):
 * - `priority`: usado por `UL_SCHED_PRIORITY`.
 * - `remaining_time`: usado por SJF/SRTN.
 * - `deadline`/`abs_deadline`: usado por EDF.
 * - `quantum`: contador del quantum restante para Round-Robin.
 *
 * @note Muchos campos se inicializan a 0 y pueden ser configurados por capas
 *       superiores (simulador/sistema) antes de entrar al scheduler.
 */
typedef struct {
    int tid;

    int priority;

    int arrival_time;
    int service_time;
    int remaining_time;

    int deadline;
    int wcet_ticks;
    int period_ticks;
    int abs_deadline;

    int quantum;

    ul_thread_state_t state;

    ul_thread_entry_fn entry;
    void* arg;

    void* user_data;
    /**
     * @brief Handle del backend (FreeRTOS/POSIX) asociado al hilo.
     *
     * Es administrado por `ul_thread_backend_*`.
     */
    void* backend_handle;
} ul_thread_t;

/**
 * @brief Inicializa un hilo ULT con valores base.
 *
 * Deja el hilo en estado `UL_THREAD_WAITING` y configura:
 * - `service_time` y `remaining_time` con el valor provisto
 * - parámetros de EDF (WCET/period/deadlines) a 0 o valores por defecto
 * - punteros (`entry`, `arg`, `user_data`, `backend_handle`) en NULL
 *
 * @param thread Hilo a inicializar (no NULL).
 * @param tid Identificador lógico del hilo.
 * @param priority Prioridad (mayor valor => mayor prioridad).
 * @param service_time Tiempo de servicio inicial en "ticks" lógicos.
 */
void ul_thread_init(
    ul_thread_t* thread,
    int tid,
    int priority,
    int service_time
);

/**
 * @brief Actualiza el estado de un hilo.
 * @param thread Hilo a modificar (no NULL).
 * @param state Nuevo estado.
 */
void ul_thread_set_state(ul_thread_t* thread, ul_thread_state_t state);

/**
 * @brief Indica si el hilo se encuentra finalizado.
 * @param thread Hilo a consultar.
 * @return 1 si `thread->state == UL_THREAD_DONE`, 0 en caso contrario.
 */
int ul_thread_is_done(const ul_thread_t* thread);

#ifdef __cplusplus
}
#endif

#endif