
/**
 * @file os_log.h
 * @brief Logging interno del OS (en español).
 *
 * Este wrapper centraliza el logging del OS y evita que cada módulo tenga que formatear buffers manualmente.
 * Internamente delega a `platform_log()`.
 *
 * Importante:
 * - El OS (C puro) NO debe usar Serial/printf/delay directos.
 * - Toda salida debe pasar por `platform_log` vía estas funciones.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef OS_LOG_H
#define OS_LOG_H

/**
 * @brief Imprime un mensaje simple al log del sistema operativo.
 *
 * @param msg Cadena de texto a imprimir.
 */
void os_log(const char* msg);

/**
 * @brief Imprime un mensaje formateado al log del sistema operativo.
 *
 * @param fmt Cadena de formato estilo printf.
 * @param ... Argumentos variables para el formato.
 */
void os_logf(const char* fmt, ...);

#endif
