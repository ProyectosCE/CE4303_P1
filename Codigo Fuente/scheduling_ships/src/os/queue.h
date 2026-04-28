#ifndef QUEUE_H
#define QUEUE_H

#include "ship.h"

#define MAX_SHIPS 10

typedef struct {
    ship_t* data[MAX_SHIPS];
    int front;
    int rear;
    int size;
} queue_t;

void queue_init(queue_t* q);
int queue_is_empty(queue_t* q);
int queue_is_full(queue_t* q);

int queue_enqueue(queue_t* q, ship_t* ship);
ship_t* queue_dequeue(queue_t* q);
ship_t* queue_peek(queue_t* q);

#endif