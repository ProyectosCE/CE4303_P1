#include "os/os_sync.h"

#if defined(ARDUINO)

#include <freertos/task.h>

int os_mutex_init(os_mutex_t* mutex) {
    if (mutex == 0) return 0;

    *mutex = xSemaphoreCreateMutex();

    return *mutex != 0;
}

void os_mutex_destroy(os_mutex_t* mutex) {
    if (mutex == 0 || *mutex == 0) return;

    vSemaphoreDelete(*mutex);
    *mutex = 0;
}

void os_mutex_lock(os_mutex_t* mutex) {
    if (mutex == 0 || *mutex == 0) return;

    xSemaphoreTake(*mutex, portMAX_DELAY);
}

void os_mutex_unlock(os_mutex_t* mutex) {
    if (mutex == 0 || *mutex == 0) return;

    xSemaphoreGive(*mutex);
}

void os_sync_sleep_ms(int milliseconds) {
    if (milliseconds <= 0) return;

    vTaskDelay(pdMS_TO_TICKS(milliseconds));
}

#else

#include <time.h>

int os_mutex_init(os_mutex_t* mutex) {
    if (mutex == 0) return 0;

    return pthread_mutex_init(mutex, 0) == 0;
}

void os_mutex_destroy(os_mutex_t* mutex) {
    if (mutex == 0) return;

    (void)pthread_mutex_destroy(mutex);
}

void os_mutex_lock(os_mutex_t* mutex) {
    if (mutex == 0) return;

    (void)pthread_mutex_lock(mutex);
}

void os_mutex_unlock(os_mutex_t* mutex) {
    if (mutex == 0) return;

    (void)pthread_mutex_unlock(mutex);
}

void os_sync_sleep_ms(int milliseconds) {
    if (milliseconds <= 0) return;

    struct timespec request;
    request.tv_sec = milliseconds / 1000;
    request.tv_nsec = (long)(milliseconds % 1000) * 1000000L;

    (void)nanosleep(&request, 0);
}

#endif