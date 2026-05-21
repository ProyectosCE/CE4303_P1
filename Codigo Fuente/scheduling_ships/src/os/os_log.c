/**
 * @file os_log.c
 * @brief Implementacion del sistema de registro de eventos y mensajes de depuracion.
 *
 * El logger centraliza la salida de informacion operacional del simulador. Se
 * usa para mensajes informativos, advertencias, errores y eventos por tick con
 * contexto temporal.
 */

#include "os/os_log.h"

#include <stdarg.h>
#include <stdio.h>

/**
 * @brief Indica si el log global esta habilitado.
 */
static int g_os_log_enabled = 1;

/**
 * @brief Activa o desactiva toda la salida de log.
 * @param enabled Valor no nulo para habilitar el logger, 0 para deshabilitarlo.
 */
void os_log_set_enabled(int enabled) {
    g_os_log_enabled = enabled;
}

/**
 * @brief Imprime un mensaje formateado con prefijo de nivel.
 * @param level Etiqueta textual del nivel de log.
 * @param fmt Cadena de formato compatible con printf.
 * @param args Lista de argumentos variable ya inicializada.
 */
static void os_log_vprint(
    const char* level,
    const char* fmt,
    va_list args
) {
    if (!g_os_log_enabled) return;

    printf("[%s] ", level);
    vprintf(fmt, args);
    printf("\n");
}

/**
 * @brief Registra un mensaje informativo.
 * @param fmt Cadena de formato compatible con printf.
 */
void os_log_info(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    os_log_vprint("INFO", fmt, args);
    va_end(args);
}

/**
 * @brief Registra una advertencia.
 * @param fmt Cadena de formato compatible con printf.
 */
void os_log_warn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    os_log_vprint("WARN", fmt, args);
    va_end(args);
}

/**
 * @brief Registra un error.
 * @param fmt Cadena de formato compatible con printf.
 */
void os_log_error(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    os_log_vprint("ERROR", fmt, args);
    va_end(args);
}

/**
 * @brief Registra un evento asociado a un tick logico de la simulacion.
 * @param tick Tick en el que ocurre el evento.
 * @param event Nombre corto del evento.
 * @param fmt Cadena de formato compatible con printf.
 */
void os_log_tick_event(
    int tick,
    const char* event,
    const char* fmt,
    ...
) {
    if (!g_os_log_enabled) return;

    printf("[tick=%d] %s ", tick, event);

    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);

    printf("\n");
}