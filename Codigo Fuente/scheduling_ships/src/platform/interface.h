#ifndef PLATFORM_INTERFACE_H
#define PLATFORM_INTERFACE_H

/**
 * @file interface.h
 * @brief API de abstracción de plataforma.
 *
 * @details
 * Esta interfaz separa la lógica del OS (C puro) de la implementación específica
 * de la plataforma (ESP32 o simulación en PC).
 *
 * Reglas:
 * - El OS solo puede usar estas funciones (no Serial/delay/printf directos).
 * - La plataforma implementa estas funciones en el target correspondiente.
 */

// Logging
/**
 * @brief Emite un mensaje de log.
 *
 * @details
 * En ESP32 típicamente imprime por Serial.
 * En SIM típicamente imprime por stdout.
 */
void platform_log(const char* msg);

// Tiempo
/**
 * @brief Bloquea/espera una cantidad de milisegundos.
 *
 * @details
 * En ESP32 delega a `delay(ms)`.
 * En SIM delega a un sleep (ej: nanosleep).
 */
void platform_delay_ms(int ms);

#endif