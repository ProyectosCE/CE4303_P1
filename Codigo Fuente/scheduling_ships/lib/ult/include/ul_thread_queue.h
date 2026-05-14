#ifndef UL_THREAD_QUEUE_H
#define UL_THREAD_QUEUE_H

#include "ul_thread.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef UL_THREAD_QUEUE_MAX
#define UL_THREAD_QUEUE_MAX 8
#endif

typedef int (*ul_thread_better_fn)(
    const ul_thread_t* a,
    const ul_thread_t* b,
    void* ctx
);

typedef struct {
    ul_thread_t* data[UL_THREAD_QUEUE_MAX];
    int front;
    int rear;
    int size;
} ul_thread_queue_t;

void ul_thread_queue_init(ul_thread_queue_t* q);

int ul_thread_queue_is_empty(const ul_thread_queue_t* q);
int ul_thread_queue_is_full(const ul_thread_queue_t* q);
int ul_thread_queue_size(const ul_thread_queue_t* q);

int ul_thread_queue_contains(const ul_thread_queue_t* q, const ul_thread_t* thread);

int ul_thread_queue_enqueue(ul_thread_queue_t* q, ul_thread_t* thread);
int ul_thread_queue_enqueue_unique(ul_thread_queue_t* q, ul_thread_t* thread);

ul_thread_t* ul_thread_queue_dequeue(ul_thread_queue_t* q);
ul_thread_t* ul_thread_queue_peek(const ul_thread_queue_t* q);

int ul_thread_queue_remove(ul_thread_queue_t* q, ul_thread_t* thread);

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