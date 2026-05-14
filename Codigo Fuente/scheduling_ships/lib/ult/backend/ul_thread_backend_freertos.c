#include "ul_thread_backend.h"

#if defined(ARDUINO)

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static void ul_thread_freertos_trampoline(void* arg) {
    ul_thread_t* thread = (ul_thread_t*)arg;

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
        thread->backend_handle = 0;
        return 0;
    }

    thread->backend_handle = (void*)handle;
    return 1;
}

void ul_thread_backend_wake(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    xTaskNotifyGive((TaskHandle_t)thread->backend_handle);
}

void ul_thread_backend_sleep_until_wake(void) {
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

void ul_thread_backend_delete(ul_thread_t* thread) {
    if (thread == 0 || thread->backend_handle == 0) return;

    TaskHandle_t handle = (TaskHandle_t)thread->backend_handle;
    thread->backend_handle = 0;

    vTaskDelete(handle);
}

void ul_thread_backend_yield(void) {
    taskYIELD();
}

unsigned long ul_thread_backend_now_ticks(void) {
    return (unsigned long)xTaskGetTickCount();
}

#endif