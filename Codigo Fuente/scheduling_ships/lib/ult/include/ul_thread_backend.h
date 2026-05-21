#ifndef UL_THREAD_BACKEND_H
#define UL_THREAD_BACKEND_H

#include "ul_thread.h"

/**
 * @file ul_thread_backend.h
 * @brief API de integración del runtime ULT con el backend de ejecución.
 * @ingroup ult
 *
 * La capa backend materializa la ejecución real de un `ul_thread_t` en el
 * sistema subyacente:
 * - En Arduino/ESP32: tareas FreeRTOS (pinned a un core)
 * - En simulación: hilos POSIX (pthread)
 *
 * Además provee primitivas de sincronización por pasos (step_done/await) para
 * permitir que un scheduler externo avance "tick a tick" sin adelantar la
 * ejecución del hilo.
 */

#ifdef __cplusplus
extern "C" {
#endif

int ul_thread_backend_create_static_pinned(
    ul_thread_t* thread,
    const char* name,
    unsigned int stack_bytes,
    int priority,
    int core_id,
    void* stack_buffer,
    void* task_buffer
);

/**
 * @brief Despierta/notifica al hilo (si el backend lo soporta).
 * @param thread Hilo objetivo.
 */
void ul_thread_backend_wake(ul_thread_t* thread);

/**
 * @brief Bloquea el hilo actual hasta recibir un "wake".
 */
void ul_thread_backend_sleep_until_wake(void);

/**
 * @brief Finaliza y libera recursos del backend asociados al hilo.
 * @param thread Hilo objetivo.
 */
void ul_thread_backend_delete(ul_thread_t* thread);

/**
 * @brief Cede el CPU voluntariamente (yield) al scheduler del SO.
 */
void ul_thread_backend_yield(void);

/**
 * @brief Señaliza que el hilo completó su "paso" actual.
 *
 * Se usa como ack para que un scheduler externo pueda sincronizar la
 * simulación/ejecución por ticks.
 */
void ul_thread_backend_step_done(ul_thread_t* thread);

/**
 * @brief Espera (bloqueante) hasta recibir el ack de step_done.
 * @param thread Hilo objetivo.
 */
void ul_thread_backend_wait_step_done(ul_thread_t* thread);

/**
 * @brief Indica si el backend solicitó detener el hilo actual.
 *
 * En POSIX suele activarse cuando el scheduler pide delete/stop.
 * @return 1 si debe detenerse, 0 si puede continuar.
 */
int ul_thread_backend_should_stop(void);

/**
 * @brief Retorna un contador de tiempo monotónico en ticks del backend.
 *
 * - POSIX: milisegundos desde un reloj monotónico.
 * - FreeRTOS: ticks del kernel.
 */
unsigned long ul_thread_backend_now_ticks(void);

#ifdef __cplusplus
}
#endif

#endif