#ifndef OS_SYNC_H
#define OS_SYNC_H

#if defined(ARDUINO)

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

typedef SemaphoreHandle_t os_mutex_t;

#else

#include <pthread.h>

typedef pthread_mutex_t os_mutex_t;

#endif

int os_mutex_init(os_mutex_t* mutex);
void os_mutex_destroy(os_mutex_t* mutex);
void os_mutex_lock(os_mutex_t* mutex);
void os_mutex_unlock(os_mutex_t* mutex);

void os_sync_sleep_ms(int milliseconds);

#endif