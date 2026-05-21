#ifndef OS_SHIP_QUEUE_H
#define OS_SHIP_QUEUE_H

#include "os/ship.h"

typedef int (*ship_queue_better_fn)(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

typedef struct ship_queue_node {
    ship_t* ship;
    struct ship_queue_node* next;
    struct ship_queue_node* prev;
} ship_queue_node_t;

typedef struct {
    ship_queue_node_t* head;
    ship_queue_node_t* tail;
    int size;
} ship_queue_t;

void ship_queue_init(ship_queue_t* queue);
void ship_queue_destroy(ship_queue_t* queue);
void ship_queue_clear(ship_queue_t* queue);

int ship_queue_is_empty(const ship_queue_t* queue);
int ship_queue_size(const ship_queue_t* queue);

int ship_queue_contains(
    const ship_queue_t* queue,
    const ship_t* ship
);

int ship_queue_push_back(
    ship_queue_t* queue,
    ship_t* ship
);

int ship_queue_push_front(
    ship_queue_t* queue,
    ship_t* ship
);

int ship_queue_push_back_unique(
    ship_queue_t* queue,
    ship_t* ship
);

ship_t* ship_queue_pop_front(ship_queue_t* queue);
ship_t* ship_queue_peek_front(const ship_queue_t* queue);

int ship_queue_remove(
    ship_queue_t* queue,
    ship_t* ship
);

ship_t* ship_queue_peek_best(
    const ship_queue_t* queue,
    ship_queue_better_fn better,
    void* ctx
);

ship_t* ship_queue_remove_best(
    ship_queue_t* queue,
    ship_queue_better_fn better,
    void* ctx
);

int ship_queue_copy_first_priorities(
    const ship_queue_t* queue,
    int* out_priorities,
    int max_count
);

#endif