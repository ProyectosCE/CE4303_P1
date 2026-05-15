#ifndef UL_THREAD_H
#define UL_THREAD_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UL_THREAD_WAITING = 0,
    UL_THREAD_READY   = 1,
    UL_THREAD_RUNNING = 2,
    UL_THREAD_DONE    = 3
} ul_thread_state_t;

typedef void (*ul_thread_entry_fn)(void* arg);

typedef struct {
    int tid;

    int priority;

    int arrival_time;
    int service_time;
    int remaining_time;

    int deadline;
    int wcet_ticks;
    int period_ticks;
    int abs_deadline;

    int quantum;

    ul_thread_state_t state;

    ul_thread_entry_fn entry;
    void* arg;

    void* user_data;
    void* backend_handle;
} ul_thread_t;

void ul_thread_init(
    ul_thread_t* thread,
    int tid,
    int priority,
    int service_time
);

void ul_thread_set_state(ul_thread_t* thread, ul_thread_state_t state);

int ul_thread_is_done(const ul_thread_t* thread);

#ifdef __cplusplus
}
#endif

#endif