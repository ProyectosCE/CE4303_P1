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

// Files
/**
 * @brief Lee un archivo de texto completo en un buffer.
 *
 * @details
 * Retorna la cantidad de bytes leidos (sin contar el terminador),
 * o un valor <= 0 en error. Si es posible, deja el buffer terminado en '\0'.
 */
int platform_read_text_file(const char* path, char* out, int out_len);

// LEDs / PWM
/**
 * @brief Inicializa el subsistema PWM para LEDs.
 */
void platform_leds_init(void);

/**
 * @brief Ajusta el PWM de un LED por indice.
 * @param index LED index (0..N-1 segun la plataforma).
 * @param duty_0_255 PWM duty en rango 0..255.
 */
void platform_leds_set(int index, int duty_0_255);

#endif