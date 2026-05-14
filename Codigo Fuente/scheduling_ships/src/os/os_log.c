#include "os/os_log.h"

#include "../platform/interface.h"

#include <stdarg.h>
#include <stdio.h>

/**
 * @file os_log.c
 * @brief Implementación de logging interno del OS.
 */

void os_log(const char* msg) {
    if (msg == 0) return;
    platform_log(msg);
}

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
