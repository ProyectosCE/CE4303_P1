#ifndef UL_THREAD_QUEUE_H
#define UL_THREAD_QUEUE_H

#include "ul_thread.h"

/**
 * @file ul_thread_queue.h
 * @brief Cola circular fija de punteros a `ul_thread_t`.
 * @ingroup ult
 *
 * Esta cola se usa como estructura auxiliar para manejar conjuntos de hilos
 * (ready/waiting/etc.) sin asignación dinámica.
 *
 * @note No es thread-safe por sí sola. Si se usa desde múltiples hilos reales,
 *       proteger con `ul_thread_sync_lock()`/`ul_thread_sync_unlock()`.
 */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef UL_THREAD_QUEUE_MAX
#define UL_THREAD_QUEUE_MAX 8
#endif

/**
 * @brief Función de comparación (orden parcial) usada para elegir el "mejor" hilo.
 *
 * @param a Candidato A.
 * @param b Candidato B.
 * @param ctx Contexto opaco para el comparador.
 * @return 1 si A es mejor que B, 0 en caso contrario.
 */
typedef int (*ul_thread_better_fn)(
    const ul_thread_t* a,
    const ul_thread_t* b,
    void* ctx
);

typedef struct {
    /** Buffer circular fijo de punteros. */
    ul_thread_t* data[UL_THREAD_QUEUE_MAX];
    /** Índice del primer elemento válido. */
    int front;
    /** Índice del último elemento válido (o -1 si está vacía). */
    int rear;
    /** Cantidad de elementos actualmente almacenados. */
    int size;
} ul_thread_queue_t;

/** @brief Inicializa la cola (vacía y con punteros NULL). */
void ul_thread_queue_init(ul_thread_queue_t* q);

/** @brief Retorna 1 si la cola está vacía o `q` es NULL. */
int ul_thread_queue_is_empty(const ul_thread_queue_t* q);
/** @brief Retorna 1 si la cola alcanzó `UL_THREAD_QUEUE_MAX`. */
int ul_thread_queue_is_full(const ul_thread_queue_t* q);
/** @brief Retorna la cantidad de elementos (0 si `q` es NULL). */
int ul_thread_queue_size(const ul_thread_queue_t* q);

/**
 * @brief Verifica si un hilo ya está presente en la cola.
 * @return 1 si se encuentra, 0 si no.
 */
int ul_thread_queue_contains(const ul_thread_queue_t* q, const ul_thread_t* thread);

/**
 * @brief Encola un hilo al final.
 * @return 1 si se encoló, 0 si `q`/`thread` es NULL o la cola está llena.
 */
int ul_thread_queue_enqueue(ul_thread_queue_t* q, ul_thread_t* thread);

/**
 * @brief Encola un hilo solo si no estaba previamente.
 *
 * @return 1 si el hilo ya estaba o si se encoló correctamente;
 *         0 si falla por cola llena o argumentos inválidos.
 */
int ul_thread_queue_enqueue_unique(ul_thread_queue_t* q, ul_thread_t* thread);

/**
 * @brief Desencola el primer elemento.
 * @return Puntero al hilo, o NULL si la cola está vacía.
 */
ul_thread_t* ul_thread_queue_dequeue(ul_thread_queue_t* q);

/**
 * @brief Observa el primer elemento sin removerlo.
 * @return Puntero al hilo, o NULL si la cola está vacía.
 */
ul_thread_t* ul_thread_queue_peek(const ul_thread_queue_t* q);

/**
 * @brief Remueve una instancia específica del hilo (si existe).
 *
 * @param q Cola.
 * @param thread Hilo a remover.
 * @return 1 si se removió, 0 si no estaba o por argumentos inválidos.
 */
int ul_thread_queue_remove(ul_thread_queue_t* q, ul_thread_t* thread);

/** @brief Vacía la cola (mantiene el objeto `q` válido). */
void ul_thread_queue_clear(ul_thread_queue_t* q);

ul_thread_t* ul_thread_queue_peek_best(
    const ul_thread_queue_t* q,
    ul_thread_better_fn better,
    void* ctx
);

ul_thread_t* ul_thread_queue_remove_best(
    ul_thread_queue_t* q,
    ul_thread_better_fn better,
    void* ctx
);

#ifdef __cplusplus
}
#endif

#endif