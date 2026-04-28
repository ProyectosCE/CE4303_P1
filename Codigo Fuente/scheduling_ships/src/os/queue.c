#include "queue.h"

void queue_init(queue_t* q) {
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

int queue_enqueue(queue_t* q, ship_t* ship) {
    if (queue_is_full(q)) return 0;

    q->rear = (q->rear + 1) % MAX_SHIPS;
    q->data[q->rear] = ship;
    q->size++;

    return 1;
}

ship_t* queue_dequeue(queue_t* q) {
    if (queue_is_empty(q)) return 0;

    ship_t* s = q->data[q->front];
    q->front = (q->front + 1) % MAX_SHIPS;
    q->size--;

    return s;
}

ship_t* queue_peek(queue_t* q) {
    if (queue_is_empty(q)) return 0;
    return q->data[q->front];
}