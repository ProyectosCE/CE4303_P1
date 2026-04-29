#include "queue.h"

/**
 * @file queue.c
 * @brief Implementación de cola circular.
 */

void queue_init(queue_t* q) {
    // Invariante: con size=0, front apunta al primer elemento y rear es irrelevante.
    q->front = 0;
    q->rear = -1;
    q->size = 0;
}

int queue_is_empty(queue_t* q) {
    return q->size == 0;
}

int queue_is_full(queue_t* q) {
    return q->size == MAX_SHIPS;
}

int queue_enqueue(queue_t* q, pcb_t* pcb) {
    if (queue_is_full(q)) return 0;

    // Avanza rear circularmente y escribe el nuevo elemento.
    q->rear = (q->rear + 1) % MAX_SHIPS;
    q->data[q->rear] = pcb;
    q->size++;

    return 1;
}

pcb_t* queue_dequeue(queue_t* q) {
    if (queue_is_empty(q)) return 0;

    pcb_t* p = q->data[q->front];
    // Avanza front circularmente.
    q->front = (q->front + 1) % MAX_SHIPS;
    q->size--;

    return p;
}

pcb_t* queue_peek(queue_t* q) {
    if (queue_is_empty(q)) return 0;
    return q->data[q->front];
}