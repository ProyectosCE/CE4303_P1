/**
 * @file os_log.h
 * @brief Declaraciones para el sistema de registro de eventos y mensajes.
 */

#ifndef OS_LOG_H
#define OS_LOG_H

/**
 * @brief Niveles de registro disponibles.
 */
typedef enum {
    OS_LOG_LEVEL_INFO = 0, /**< Mensajes informativos. */
    OS_LOG_LEVEL_WARN, /**< Mensajes de advertencia. */
    OS_LOG_LEVEL_ERROR /**< Mensajes de error. */
} os_log_level_t;

/**
 * @brief Habilita o deshabilita el sistema de registro.
 *
 * @param enabled 1 para habilitar, 0 para deshabilitar.
 */
void os_log_set_enabled(int enabled);

/**
 * @brief Registra un mensaje informativo.
 *
 * @param fmt Formato del mensaje.
 * @param ... Argumentos adicionales para el formato.
 */
void os_log_info(const char* fmt, ...);

/**
 * @brief Registra un mensaje de advertencia.
 *
 * @param fmt Formato del mensaje.
 * @param ... Argumentos adicionales para el formato.
 */
void os_log_warn(const char* fmt, ...);

/**
 * @brief Registra un mensaje de error.
 *
 * @param fmt Formato del mensaje.
 * @param ... Argumentos adicionales para el formato.
 */
void os_log_error(const char* fmt, ...);

/**
 * @brief Registra un evento asociado a un tick específico.
 *
 * @param tick Número de tick asociado al evento.
 * @param event Descripción del evento.
 * @param fmt Formato del mensaje adicional.
 * @param ... Argumentos adicionales para el formato.
 */
void os_log_tick_event(
    int tick,
    const char* event,
    const char* fmt,
    ...
);

#endif