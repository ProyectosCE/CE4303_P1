#ifndef OS_QUEUE_H
#define OS_QUEUE_H

#include "os/pcb.h"

#define MAX_SHIPS 4

typedef struct {
    pcb_t* data[MAX_SHIPS];
    int front;
    int rear;
    int size;
} queue_t;

void queue_init(queue_t* q);

int queue_is_empty(const queue_t* q);
int queue_is_full(const queue_t* q);
int queue_size(const queue_t* q);

int queue_contains(const queue_t* q, const pcb_t* pcb);

int queue_enqueue(queue_t* q, pcb_t* pcb);
int queue_enqueue_unique(queue_t* q, pcb_t* pcb);

pcb_t* queue_dequeue(queue_t* q);
pcb_t* queue_peek(const queue_t* q);

int queue_remove(queue_t* q, pcb_t* pcb);

void queue_clear(queue_t* q);

#endif