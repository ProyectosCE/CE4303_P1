#include "ul_thread_sync.h"

#if defined(ARDUINO)

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

static SemaphoreHandle_t g_ul_thread_mutex = 0;

void ul_thread_sync_init(void) {
    if (g_ul_thread_mutex != 0) return;
    g_ul_thread_mutex = xSemaphoreCreateMutex();
}

void ul_thread_sync_lock(void) {
    if (g_ul_thread_mutex == 0) {
        ul_thread_sync_init();
    }

    if (g_ul_thread_mutex != 0) {
        xSemaphoreTake(g_ul_thread_mutex, portMAX_DELAY);
    }
}

void ul_thread_sync_unlock(void) {
    if (g_ul_thread_mutex != 0) {
        xSemaphoreGive(g_ul_thread_mutex);
    }
}

#else

#include <pthread.h>

static pthread_mutex_t g_ul_thread_mutex = PTHREAD_MUTEX_INITIALIZER;

void ul_thread_sync_init(void) {
}

void ul_thread_sync_lock(void) {
    (void)pthread_mutex_lock(&g_ul_thread_mutex);
}

void ul_thread_sync_unlock(void) {
    (void)pthread_mutex_unlock(&g_ul_thread_mutex);
}

#endif