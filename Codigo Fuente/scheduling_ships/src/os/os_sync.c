#include "os_sync.h"

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

static SemaphoreHandle_t g_os_mutex = 0;

void os_sync_init(void) {
    if (g_os_mutex != 0) return;
    g_os_mutex = xSemaphoreCreateMutex();
}

void os_sync_lock(void) {
    if (g_os_mutex == 0) {
        os_sync_init();
    }
    if (g_os_mutex != 0) {
        xSemaphoreTake(g_os_mutex, portMAX_DELAY);
    }
}

void os_sync_unlock(void) {
    if (g_os_mutex != 0) {
        xSemaphoreGive(g_os_mutex);
    }
}
#else
void os_sync_init(void) {
}

void os_sync_lock(void) {
}

void os_sync_unlock(void) {
}
#endif
