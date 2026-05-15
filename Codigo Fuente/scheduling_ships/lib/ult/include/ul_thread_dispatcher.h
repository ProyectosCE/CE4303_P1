#ifndef UL_THREAD_DISPATCHER_H
#define UL_THREAD_DISPATCHER_H

#include "ul_thread.h"

/**
 * @file ul_thread_dispatcher.h
 * @brief Dispatcher: mantiene y actualiza el hilo "current".
 * @ingroup ult
 *
 * El dispatcher es una capa mínima para:
 * - Registrar cuál hilo está corriendo
 * - Marcar transiciones de estado RUNNING/READY/DONE
 * - Proveer primitivas de preemption y yield
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    /** Hilo actualmente despachado; NULL si no hay uno corriendo. */
    ul_thread_t* current;
} ul_thread_dispatcher_t;

/** @brief Inicializa el dispatcher sin hilo actual. */
void ul_thread_dispatcher_init(ul_thread_dispatcher_t* dispatcher);

ul_thread_t* ul_thread_dispatcher_current(
    const ul_thread_dispatcher_t* dispatcher
);

/**
 * @brief Marca un hilo como "current" y lo pasa a estado RUNNING.
 * @return 1 si se despachó, 0 si argumentos inválidos.
 */
int ul_thread_dispatcher_dispatch(
    ul_thread_dispatcher_t* dispatcher,
    ul_thread_t* thread
);

/**
 * @brief Preempta el hilo actual y lo devuelve (si existía).
 *
 * Si el hilo no estaba DONE, se marca READY. Luego `current` queda en NULL.
 *
 * @return Hilo previamente en ejecución, o NULL.
 */
ul_thread_t* ul_thread_dispatcher_preempt_current(
    ul_thread_dispatcher_t* dispatcher
);

/**
 * @brief Limpia el `current` si coincide con el hilo provisto.
 * @note No modifica el estado del hilo.
 */
void ul_thread_dispatcher_clear_if_current(
    ul_thread_dispatcher_t* dispatcher,
    ul_thread_t* thread
);

/**
 * @brief Marca el hilo actual como DONE y limpia `current`.
 */
void ul_thread_dispatcher_finish_current(
    ul_thread_dispatcher_t* dispatcher
);

/**
 * @brief Fuerza un yield del hilo actual hacia el backend.
 */
void ul_thread_dispatcher_yield_current(void);

#ifdef __cplusplus
}
#endif

#endif