#ifndef OS_LOG_H
#define OS_LOG_H

/**
 * @file os_log.h
 * @brief Logging interno del OS (en español).
 *
 * @details
 * Este wrapper centraliza el logging del OS y evita que cada módulo tenga que
 * formatear buffers manualmente. Internamente delega a `platform_log()`.
 *
 * Importante:
 * - El OS (C puro) NO debe usar Serial/printf/delay directos.
 * - Toda salida debe pasar por `platform_log` vía estas funciones.
 */

// Logging del OS (capa C pura). Siempre debe usar platform_log internamente.
// Todo mensaje se espera en español.

void os_log(const char* msg);
void os_logf(const char* fmt, ...);

#endif
