#include "ul_thread_backend.h"

/**
 * @file ul_thread_backend_freertos.c
 * @brief Backend FreeRTOS (ESP32/Arduino) para ejecutar `ul_thread_t`.
 * @ingroup ult
 *
 * Primitivas usadas:
 * - Wake/Sleep: Task Notifications (`xTaskNotifyGive` / `ulTaskNotifyTake`).
 * - Ack de pasos: semáforo binario (`done_sem`).
 * - Creación: tarea estática pinned a core (`xTaskCreateStaticPinnedToCore`).
 */

#if defined(ARDUINO)

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

#include <string.h>

typedef struct {
    TaskHandle_t task_handle;

    SemaphoreHandle_t done_sem;
    StaticSemaphore_t done_sem_buffer;
} ul_freertos_task_t;

static void ul_thread_freertos_trampoline(void* arg) {
    ul_thread_t* thread = (ul_thread_t*)arg;

    /* Ejecuta la entry del ULT y finaliza la tarea FreeRTOS. */
    if (thread != 0 && thread->entry != 0) {
        thread->entry(thread->arg);
    }

    vTaskDelete(0);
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
    if (thread == 0) return 0;
    if (thread->entry == 0) return 0;
    if (stack_buffer == 0) return 0;
    if (task_buffer == 0) return 0;

    if (priority <= 0) {
        /* FreeRTOS requiere prioridad positiva. */
        priority = 1;
    }

    if (core_id < 0) {
        /* Default: core 1 (ESP32 suele reservar core 0 para WiFi/etc.). */
        core_id = 1;
    }

    ul_freertos_task_t* backend =
        (ul_freertos_task_t*)pvPortMalloc(sizeof(*backend));

    if (backend == 0) {
        thread->backend_handle = 0;
        return 0;
    }

    memset(backend, 0, sizeof(*backend));

    backend->done_sem =
        xSemaphoreCreateBinaryStatic(&backend->done_sem_buffer);

    if (backend->done_sem == 0) {
        vPortFree(backend);
        thread->backend_handle = 0;
        return 0;
    }

    TaskHandle_t handle = xTaskCreateStaticPinnedToCore(
        ul_thread_freertos_trampoline,
        name,
        stack_bytes,
        (void*)thread,
        (UBaseType_t)priority,
        (StackType_t*)stack_buffer,
        (StaticTask_t*)task_buffer,
        (BaseType_t)core_id
    );

    if (handle == 0) {
        vPortFree(backend);
        thread->backend_handle = 0;
        return 0;
    }

    backend->task_handle = handle;
    thread->backend_handle = (void*)backend;

    return 1;
}

void ul_thread_backend_wake(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    ul_freertos_task_t* backend =
        (ul_freertos_task_t*)thread->backend_handle;

    if (backend->task_handle == 0) return;

    /* Notificación contable: incrementa un contador interno del task. */
    xTaskNotifyGive(backend->task_handle);
}

void ul_thread_backend_sleep_until_wake(void) {
    /* Espera indefinida hasta recibir al menos una notificación. */
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

void ul_thread_backend_step_done(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    ul_freertos_task_t* backend =
        (ul_freertos_task_t*)thread->backend_handle;

    if (backend->done_sem == 0) return;

    xSemaphoreGive(backend->done_sem);
}

void ul_thread_backend_wait_step_done(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    ul_freertos_task_t* backend =
        (ul_freertos_task_t*)thread->backend_handle;

    if (backend->done_sem == 0) return;

    xSemaphoreTake(backend->done_sem, portMAX_DELAY);
}

void ul_thread_backend_delete(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    ul_freertos_task_t* backend =
        (ul_freertos_task_t*)thread->backend_handle;

    TaskHandle_t handle = backend->task_handle;

    thread->backend_handle = 0;
    backend->task_handle = 0;

    if (handle != 0) {
        vTaskDelete(handle);
    }

    vPortFree(backend);
}

void ul_thread_backend_yield(void) {
    taskYIELD();
}

int ul_thread_backend_should_stop(void) {
    return 0;
}

unsigned long ul_thread_backend_now_ticks(void) {
    return (unsigned long)xTaskGetTickCount();
}

#endif