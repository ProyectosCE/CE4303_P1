/**
 * @file os_sync.c
 * @brief Implementacion multiplataforma de mutex y utilidades de espera.
 *
 * Este modulo abstrae la sincronizacion basica para que la aplicacion pueda
 * ejecutarse tanto sobre FreeRTOS/Arduino como sobre un entorno POSIX de
 * simulacion o pruebas de escritorio.
 */

#include "os/os_sync.h"

#if defined(ARDUINO)

#include <freertos/task.h>

/**
 * @brief Inicializa un mutex compatible con FreeRTOS.
 * @param mutex Mutex de salida.
 * @return 1 si pudo crearse correctamente, 0 en caso contrario.
 */
int os_mutex_init(os_mutex_t* mutex) {
    if (mutex == 0) return 0;

    *mutex = xSemaphoreCreateMutex();

    return *mutex != 0;
}

/**
 * @brief Destruye un mutex de FreeRTOS.
 * @param mutex Mutex a liberar.
 */
void os_mutex_destroy(os_mutex_t* mutex) {
    if (mutex == 0 || *mutex == 0) return;

    vSemaphoreDelete(*mutex);
    *mutex = 0;
}

/**
 * @brief Bloquea un mutex de FreeRTOS.
 * @param mutex Mutex a tomar.
 */
void os_mutex_lock(os_mutex_t* mutex) {
    if (mutex == 0 || *mutex == 0) return;

    xSemaphoreTake(*mutex, portMAX_DELAY);
}

/**
 * @brief Libera un mutex de FreeRTOS.
 * @param mutex Mutex a liberar.
 */
void os_mutex_unlock(os_mutex_t* mutex) {
    if (mutex == 0 || *mutex == 0) return;

    xSemaphoreGive(*mutex);
}

/**
 * @brief Suspende la tarea actual por una cantidad de milisegundos.
 * @param milliseconds Duracion de la espera.
 */
void os_sync_sleep_ms(int milliseconds) {
    if (milliseconds <= 0) return;

    vTaskDelay(pdMS_TO_TICKS(milliseconds));
}

#else

#include <time.h>

/**
 * @brief Inicializa un mutex POSIX.
 * @param mutex Mutex de salida.
 * @return 1 si pudo inicializarse correctamente, 0 en caso contrario.
 */
int os_mutex_init(os_mutex_t* mutex) {
    if (mutex == 0) return 0;

    return pthread_mutex_init(mutex, 0) == 0;
}

/**
 * @brief Destruye un mutex POSIX.
 * @param mutex Mutex a liberar.
 */
void os_mutex_destroy(os_mutex_t* mutex) {
    if (mutex == 0) return;

    (void)pthread_mutex_destroy(mutex);
}

/**
 * @brief Bloquea un mutex POSIX.
 * @param mutex Mutex a tomar.
 */
void os_mutex_lock(os_mutex_t* mutex) {
    if (mutex == 0) return;

    (void)pthread_mutex_lock(mutex);
}

/**
 * @brief Libera un mutex POSIX.
 * @param mutex Mutex a liberar.
 */
void os_mutex_unlock(os_mutex_t* mutex) {
    if (mutex == 0) return;

    (void)pthread_mutex_unlock(mutex);
}

/**
 * @brief Suspende la ejecucion del hilo actual por milisegundos.
 * @param milliseconds Duracion de la espera.
 */
void os_sync_sleep_ms(int milliseconds) {
    if (milliseconds <= 0) return;

    struct timespec request;
    request.tv_sec = milliseconds / 1000;
    request.tv_nsec = (long)(milliseconds % 1000) * 1000000L;

    (void)nanosleep(&request, 0);
}

#endif