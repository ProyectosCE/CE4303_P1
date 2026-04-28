#ifndef QUEUE_H
#define QUEUE_H

#include "pcb.h"

#define MAX_SHIPS 10

typedef struct {
    pcb_t* data[MAX_SHIPS];
    int front;
    int rear;
    int size;
} queue_t;

void queue_init(queue_t* q);
int queue_is_empty(queue_t* q);
int queue_is_full(queue_t* q);

int queue_enqueue(queue_t* q, pcb_t* pcb);
pcb_t* queue_dequeue(queue_t* q);
pcb_t* queue_peek(queue_t* q);

#endif