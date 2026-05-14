#include "os/queue.h"

void queue_init(queue_t* q) {
    if (q == 0) return;

    q->front = 0;
    q->rear = -1;
    q->size = 0;

    for (int i = 0; i < MAX_SHIPS; i++) {
        q->data[i] = 0;
    }
}

int queue_is_empty(const queue_t* q) {
    return (q == 0 || q->size == 0);
}

int queue_is_full(const queue_t* q) {
    return (q != 0 && q->size >= MAX_SHIPS);
}

int queue_size(const queue_t* q) {
    if (q == 0) return 0;
    return q->size;
}

int queue_contains(const queue_t* q, const pcb_t* pcb) {
    if (q == 0 || pcb == 0) return 0;

    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % MAX_SHIPS;

        if (q->data[idx] == pcb) {
            return 1;
        }
    }

    return 0;
}

int queue_enqueue(queue_t* q, pcb_t* pcb) {
    if (q == 0 || pcb == 0) return 0;
    if (queue_is_full(q)) return 0;

    q->rear = (q->rear + 1) % MAX_SHIPS;
    q->data[q->rear] = pcb;
    q->size++;

    return 1;
}

int queue_enqueue_unique(queue_t* q, pcb_t* pcb) {
    if (q == 0 || pcb == 0) return 0;

    if (queue_contains(q, pcb)) {
        return 1;
    }

    return queue_enqueue(q, pcb);
}

pcb_t* queue_dequeue(queue_t* q) {
    if (queue_is_empty(q)) return 0;

    pcb_t* p = q->data[q->front];
    q->data[q->front] = 0;

    q->front = (q->front + 1) % MAX_SHIPS;
    q->size--;

    if (q->size == 0) {
        q->front = 0;
        q->rear = -1;
    }

    return p;
}

pcb_t* queue_peek(const queue_t* q) {
    if (queue_is_empty(q)) return 0;
    return q->data[q->front];
}

int queue_remove(queue_t* q, pcb_t* pcb) {
    if (q == 0 || pcb == 0 || q->size == 0) return 0;

    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % MAX_SHIPS;

        if (q->data[idx] != pcb) {
            continue;
        }

        for (int j = i; j < q->size - 1; j++) {
            int curr = (q->front + j) % MAX_SHIPS;
            int next = (q->front + j + 1) % MAX_SHIPS;
            q->data[curr] = q->data[next];
        }

        int last = (q->front + q->size - 1) % MAX_SHIPS;
        q->data[last] = 0;

        q->size--;

        if (q->size == 0) {
            q->front = 0;
            q->rear = -1;
        } else {
            q->rear = (q->front + q->size - 1) % MAX_SHIPS;
        }

        return 1;
    }

    return 0;
}

void queue_clear(queue_t* q) {
    if (q == 0) return;

    for (int i = 0; i < MAX_SHIPS; i++) {
        q->data[i] = 0;
    }

    q->front = 0;
    q->rear = -1;
    q->size = 0;
}