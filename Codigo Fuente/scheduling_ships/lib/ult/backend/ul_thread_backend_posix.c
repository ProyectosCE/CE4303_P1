#define _POSIX_C_SOURCE 200809L

#include "ul_thread_backend.h"

/**
 * @file ul_thread_backend_posix.c
 * @brief Backend POSIX (pthread) para ejecutar `ul_thread_t` en el simulador.
 * @ingroup ult
 *
 * Diseño:
 * - Cada `ul_thread_t` se materializa como un `pthread`.
 * - El "despertar" se modela con un contador `notify_count` + `pthread_cond_t`.
 *   Esto actúa como un semáforo contable simple para evitar perder señales.
 * - La sincronización por pasos usa `done_count` + `done_cond` para ack.
 * - Se usa TLS (`pthread_key_t`) para obtener el task actual desde funciones
 *   globales (sleep/yield/should_stop) sin pasar punteros explícitos.
 */

#if !defined(ARDUINO)

#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include <sched.h>

typedef struct {
    pthread_t pthread;
    pthread_mutex_t mutex;
    pthread_cond_t cond;

    pthread_cond_t done_cond;
    int done_count;

    int notify_count;
    int should_stop;

    ul_thread_t* thread;
} ul_posix_task_t;

static pthread_key_t g_current_task_key;
static pthread_once_t g_current_task_key_once = PTHREAD_ONCE_INIT;

static void ul_posix_make_key(void) {
    /* Key TLS para mapear "hilo POSIX actual" -> `ul_posix_task_t*`. */
    (void)pthread_key_create(&g_current_task_key, 0);
}

static ul_posix_task_t* ul_posix_current_task(void) {
    pthread_once(&g_current_task_key_once, ul_posix_make_key);
    return (ul_posix_task_t*)pthread_getspecific(g_current_task_key);
}

static void* ul_posix_trampoline(void* arg) {
    ul_posix_task_t* task = (ul_posix_task_t*)arg;

    pthread_once(&g_current_task_key_once, ul_posix_make_key);
    pthread_setspecific(g_current_task_key, task);

    /* Ejecuta la entry del ULT. El protocolo de wake/sleep se maneja afuera. */
    if (task != 0 &&
        task->thread != 0 &&
        task->thread->entry != 0) {
        task->thread->entry(task->thread->arg);
    }

    return 0;
}


void ul_thread_backend_step_done(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    ul_posix_task_t* task = (ul_posix_task_t*)thread->backend_handle;

    pthread_mutex_lock(&task->mutex);
    /* done_count funciona como semáforo contable para múltiples acks. */
    task->done_count++;
    pthread_cond_signal(&task->done_cond);
    pthread_mutex_unlock(&task->mutex);
}

void ul_thread_backend_wait_step_done(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    ul_posix_task_t* task = (ul_posix_task_t*)thread->backend_handle;

    pthread_mutex_lock(&task->mutex);

    /*
     * `pthread_cond_wait` puede despertar espuriamente; por eso se usa while.
     * También salimos si se solicitó stop.
     */
    while (task->done_count <= 0 && !task->should_stop) {
        pthread_cond_wait(&task->done_cond, &task->mutex);
    }

    if (task->done_count > 0) {
        task->done_count--;
    }

    pthread_mutex_unlock(&task->mutex);
}

int ul_thread_backend_create_static_pinned(
    ul_thread_t* thread,
    const char* name,
    unsigned int stack_bytes,
    int priority,
    int core_id,
    void* stack_buffer,
    void* task_buffer
) {
    (void)name;
    (void)stack_bytes;
    (void)priority;
    (void)core_id;
    (void)stack_buffer;
    (void)task_buffer;

    if (thread == 0) return 0;
    if (thread->entry == 0) return 0;

    ul_posix_task_t* task = (ul_posix_task_t*)calloc(1, sizeof(*task));
    if (task == 0) return 0;

    task->thread = thread;

    if (pthread_mutex_init(&task->mutex, 0) != 0) {
        free(task);
        return 0;
    }

    if (pthread_cond_init(&task->cond, 0) != 0) {
        pthread_mutex_destroy(&task->mutex);
        free(task);
        return 0;
    }

    if (pthread_cond_init(&task->done_cond, 0) != 0) {
        pthread_cond_destroy(&task->cond);
        pthread_mutex_destroy(&task->mutex);
        free(task);
        return 0;
    }

    task->done_count = 0;

    if (pthread_create(&task->pthread, 0, ul_posix_trampoline, task) != 0) {
        pthread_cond_destroy(&task->cond);
        pthread_cond_destroy(&task->done_cond);
        pthread_mutex_destroy(&task->mutex);
        free(task);
        return 0;
    }

    thread->backend_handle = (void*)task;
    return 1;
}

void ul_thread_backend_wake(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    ul_posix_task_t* task = (ul_posix_task_t*)thread->backend_handle;

    pthread_mutex_lock(&task->mutex);
    /* Contador para no perder notificaciones si llegan antes del wait. */
    task->notify_count++;
    pthread_cond_signal(&task->cond);
    pthread_mutex_unlock(&task->mutex);
}

void ul_thread_backend_sleep_until_wake(void) {
    ul_posix_task_t* task = ul_posix_current_task();
    if (task == 0) return;

    pthread_mutex_lock(&task->mutex);

    /* Espera hasta tener al menos una notificación o hasta que se pida stop. */
    while (task->notify_count <= 0 && !task->should_stop) {
        pthread_cond_wait(&task->cond, &task->mutex);
    }

    if (task->notify_count > 0) {
        task->notify_count--;
    }

    pthread_mutex_unlock(&task->mutex);
}

void ul_thread_backend_delete(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    ul_posix_task_t* task = (ul_posix_task_t*)thread->backend_handle;

    pthread_mutex_lock(&task->mutex);
    /* Señal de stop para que el hilo pueda salir de sus waits. */
    task->should_stop = 1;
    pthread_cond_signal(&task->cond);
    pthread_mutex_unlock(&task->mutex);

    pthread_join(task->pthread, 0);

    pthread_cond_destroy(&task->cond);
    pthread_cond_destroy(&task->done_cond);
    pthread_mutex_destroy(&task->mutex);

    pthread_cond_destroy(&task->done_cond);

    free(task);

    thread->backend_handle = 0;
}

void ul_thread_backend_yield(void) {
    sched_yield();
}

int ul_thread_backend_should_stop(void) {
    ul_posix_task_t* task = ul_posix_current_task();

    if (task == 0) return 0;

    pthread_mutex_lock(&task->mutex);
    int stop = task->should_stop;
    pthread_mutex_unlock(&task->mutex);

    return stop;
}

unsigned long ul_thread_backend_now_ticks(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }

    return (unsigned long)(ts.tv_sec * 1000UL + ts.tv_nsec / 1000000UL);
}

#endif