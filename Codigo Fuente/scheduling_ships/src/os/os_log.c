#include "os/os_log.h"

#include "../platform/interface.h"

#include <stdarg.h>
#include <stdio.h>

/**
 * @file os_log.c
 * @brief Implementación de logging interno del OS.
 *
 * @details
 * Esta capa encapsula el mecanismo de log para evitar dependencias directas
 * del OS hacia la salida de consola (Serial/printf). La plataforma decide
 * dónde imprimir.
 */

/**
 * @brief Escribe un mensaje de log (sin formato).
 * @param msg Mensaje NUL-terminated. Si es `NULL` se ignora.
 */
void os_log(const char* msg) {
    if (msg == 0) return;
    platform_log(msg);
}

/**
 * @brief Escribe un mensaje de log con formato estilo `printf`.
 *
 * @details
 * Usa un buffer acotado para ser seguro en embebido. Si el mensaje excede el
 * tamaño, se trunca.
 *
 * @param fmt Formato estilo `printf`.
 */
void os_logf(const char* fmt, ...) {
    if (fmt == 0) return;

    // Buffer acotado para evitar overflow en entornos embebidos.
    char buffer[160];

    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    platform_log(buffer);
}
