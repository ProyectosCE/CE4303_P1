#ifndef OS_SYNC_H
#define OS_SYNC_H

/**
 * @file os_sync.h
 * @brief Mutex simple para proteger recursos compartidos.
 */

/**
 * @brief Inicializa el mutex global.
 */
void os_sync_init(void);

/**
 * @brief Toma el mutex global (bloqueante).
 */
void os_sync_lock(void);

/**
 * @brief Libera el mutex global.
 */
void os_sync_unlock(void);

#endif
