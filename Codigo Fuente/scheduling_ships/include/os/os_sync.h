/**
 * @file os_sync.h
 * @brief Declaraciones para la sincronización de hilos y tareas.
 */

#ifndef OS_SYNC_H
#define OS_SYNC_H

#if defined(ARDUINO)

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

/**
 * @brief Tipo de dato para un mutex en FreeRTOS.
 */
typedef SemaphoreHandle_t os_mutex_t;

#else

#include <pthread.h>

/**
 * @brief Tipo de dato para un mutex en POSIX.
 */
typedef pthread_mutex_t os_mutex_t;

#endif

/**
 * @brief Inicializa un mutex.
 *
 * @param mutex Puntero al mutex a inicializar.
 * @return int 0 si la inicialización fue exitosa, un valor negativo en caso de error.
 */
int os_mutex_init(os_mutex_t* mutex);

/**
 * @brief Destruye un mutex.
 *
 * @param mutex Puntero al mutex a destruir.
 */
void os_mutex_destroy(os_mutex_t* mutex);

/**
 * @brief Bloquea un mutex.
 *
 * @param mutex Puntero al mutex a bloquear.
 */
void os_mutex_lock(os_mutex_t* mutex);

/**
 * @brief Desbloquea un mutex.
 *
 * @param mutex Puntero al mutex a desbloquear.
 */
void os_mutex_unlock(os_mutex_t* mutex);

/**
 * @brief Suspende la ejecución del hilo actual durante un tiempo especificado.
 *
 * @param milliseconds Tiempo de suspensión en milisegundos.
 */
void os_sync_sleep_ms(int milliseconds);

#endif