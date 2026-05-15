
/**
 * @file os_sync.h
 * @brief Mutex simple para proteger recursos compartidos.
 *
 * Proporciona una interfaz mínima para sincronización de acceso a recursos globales.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef OS_SYNC_H
#define OS_SYNC_H

/**
 * @brief Inicializa el mutex global utilizado para sincronización.
 */
void os_sync_init(void);

/**
 * @brief Toma el mutex global (bloqueante hasta obtenerlo).
 */
void os_sync_lock(void);

/**
 * @brief Libera el mutex global.
 */
void os_sync_unlock(void);

#endif
