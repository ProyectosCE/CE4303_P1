#include "ul_thread_sync.h"

/**
 * @file ul_thread_sync.c
 * @brief Implementación del mutex global para secciones críticas ULT.
 * @ingroup ult
 *
 * Se implementa con primitivas distintas según el entorno:
 * - ARDUINO: `SemaphoreHandle_t` (mutex FreeRTOS)
 * - POSIX: `pthread_mutex_t`
 */

#if defined(ARDUINO)

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

static SemaphoreHandle_t g_ul_thread_mutex = 0;

void ul_thread_sync_init(void) {
    if (g_ul_thread_mutex != 0) return;
    /* Mutex global; se crea una sola vez. */
    g_ul_thread_mutex = xSemaphoreCreateMutex();
}

void ul_thread_sync_lock(void) {
    if (g_ul_thread_mutex == 0) {
        /* Inicialización perezosa para tolerar llamadas tempranas. */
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
    /* En POSIX el mutex está inicializado estáticamente. */
}

void ul_thread_sync_lock(void) {
    (void)pthread_mutex_lock(&g_ul_thread_mutex);
}

void ul_thread_sync_unlock(void) {
    (void)pthread_mutex_unlock(&g_ul_thread_mutex);
}

#endif