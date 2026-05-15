#include "ul_thread_queue.h"

/**
 * @file ul_thread_queue.c
 * @brief Implementación de cola circular fija de `ul_thread_t*`.
 * @ingroup ult
 *
 * Invariantes:
 * - `0 <= size <= UL_THREAD_QUEUE_MAX`
 * - Si `size == 0` entonces `front == 0` y `rear == -1`.
 * - Los elementos válidos ocupan `size` posiciones desde `front` con wrap-around.
 */

void ul_thread_queue_init(ul_thread_queue_t* q) {
    if (q == 0) return;

    q->front = 0;
    q->rear = -1;
    q->size = 0;

    for (int i = 0; i < UL_THREAD_QUEUE_MAX; i++) {
        q->data[i] = 0;
    }
}

int ul_thread_queue_is_empty(const ul_thread_queue_t* q) {
    return (q == 0 || q->size == 0);
}

int ul_thread_queue_is_full(const ul_thread_queue_t* q) {
    return (q != 0 && q->size >= UL_THREAD_QUEUE_MAX);
}

int ul_thread_queue_size(const ul_thread_queue_t* q) {
    if (q == 0) return 0;
    return q->size;
}

int ul_thread_queue_contains(const ul_thread_queue_t* q, const ul_thread_t* thread) {
    if (q == 0 || thread == 0) return 0;

    /* Búsqueda lineal sobre las posiciones válidas de la cola circular. */
    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % UL_THREAD_QUEUE_MAX;
        if (q->data[idx] == thread) {
            return 1;
        }
    }

    return 0;
}

int ul_thread_queue_enqueue(ul_thread_queue_t* q, ul_thread_t* thread) {
    if (q == 0 || thread == 0) return 0;
    if (ul_thread_queue_is_full(q)) return 0;

    /* `rear` avanza circularmente y se inserta al final lógico. */
    q->rear = (q->rear + 1) % UL_THREAD_QUEUE_MAX;
    q->data[q->rear] = thread;
    q->size++;

    return 1;
}

int ul_thread_queue_enqueue_unique(ul_thread_queue_t* q, ul_thread_t* thread) {
    if (q == 0 || thread == 0) return 0;

    if (ul_thread_queue_contains(q, thread)) {
        return 1;
    }

    return ul_thread_queue_enqueue(q, thread);
}

ul_thread_t* ul_thread_queue_dequeue(ul_thread_queue_t* q) {
    if (ul_thread_queue_is_empty(q)) return 0;

    ul_thread_t* thread = q->data[q->front];
    q->data[q->front] = 0;

    /* `front` avanza circularmente al siguiente elemento válido. */
    q->front = (q->front + 1) % UL_THREAD_QUEUE_MAX;
    q->size--;

    if (q->size == 0) {
        /* Normaliza índices para mantener invariantes cuando queda vacía. */
        q->front = 0;
        q->rear = -1;
    }

    return thread;
}

ul_thread_t* ul_thread_queue_peek(const ul_thread_queue_t* q) {
    if (ul_thread_queue_is_empty(q)) return 0;
    return q->data[q->front];
}

int ul_thread_queue_remove(ul_thread_queue_t* q, ul_thread_t* thread) {
    if (q == 0 || thread == 0 || q->size == 0) return 0;

    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % UL_THREAD_QUEUE_MAX;

        if (q->data[idx] != thread) {
            continue;
        }

        /*
         * Elimina por compactación: desplaza hacia el frente todas las
         * posiciones posteriores dentro de la ventana válida.
         */
        for (int j = i; j < q->size - 1; j++) {
            int curr = (q->front + j) % UL_THREAD_QUEUE_MAX;
            int next = (q->front + j + 1) % UL_THREAD_QUEUE_MAX;
            q->data[curr] = q->data[next];
        }

        int last = (q->front + q->size - 1) % UL_THREAD_QUEUE_MAX;
        q->data[last] = 0;

        q->size--;

        if (q->size == 0) {
            q->front = 0;
            q->rear = -1;
        } else {
            /* `rear` siempre apunta al último elemento válido. */
            q->rear = (q->front + q->size - 1) % UL_THREAD_QUEUE_MAX;
        }

        return 1;
    }

    return 0;
}

void ul_thread_queue_clear(ul_thread_queue_t* q) {
    if (q == 0) return;

    for (int i = 0; i < UL_THREAD_QUEUE_MAX; i++) {
        q->data[i] = 0;
    }

    q->front = 0;
    q->rear = -1;
    q->size = 0;
}

ul_thread_t* ul_thread_queue_peek_best(
    const ul_thread_queue_t* q,
    ul_thread_better_fn better,
    void* ctx
) {
    if (q == 0 || better == 0 || q->size == 0) return 0;

    ul_thread_t* best = 0;

    /* Itera solo sobre los `size` elementos válidos. */
    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % UL_THREAD_QUEUE_MAX;
        ul_thread_t* current = q->data[idx];

        if (current == 0) continue;

        if (best == 0 || better(current, best, ctx)) {
            best = current;
        }
    }

    return best;
}

ul_thread_t* ul_thread_queue_remove_best(
    ul_thread_queue_t* q,
    ul_thread_better_fn better,
    void* ctx
) {
    ul_thread_t* best = ul_thread_queue_peek_best(q, better, ctx);

    if (best == 0) return 0;

    (void)ul_thread_queue_remove(q, best);

    return best;
}