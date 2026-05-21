#ifndef UL_THREAD_SYNC_H
#define UL_THREAD_SYNC_H

/**
 * @file ul_thread_sync.h
 * @brief Abstracción mínima de exclusión mutua (mutex global) para ULT.
 * @ingroup ult
 *
 * Implementación:
 * - En ESP32/Arduino: mutex FreeRTOS.
 * - En simulación POSIX: `pthread_mutex_t`.
 */

#ifdef __cplusplus
extern "C" {
#endif

void ul_thread_sync_init(void);

/**
 * @brief Toma el mutex global (bloqueante).
 * @note En FreeRTOS inicializa el mutex perezosamente si hace falta.
 */
void ul_thread_sync_lock(void);

/** @brief Libera el mutex global si está inicializado. */
void ul_thread_sync_unlock(void);

#ifdef __cplusplus
}
#endif

#endif