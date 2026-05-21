/**
 * @file platform_esp32_core.cpp
 * @brief Funciones centrales de la capa de plataforma para ESP32.
 *
 * Contiene implementaciones mínimas de logging, delay y gestión del estado
 * de dirección del canal que se exponen al código C mediante enlace "C".
 */

#include <Arduino.h>

extern "C" {
    #include "../interface.h"
}

/**
 * @brief Dirección actual del canal almacenada de forma global y volátil.
 *
 * Volátil porque puede ser leída/actualizada desde contextos concurrentes.
 */
static volatile int g_platform_canal_direction = -1;

/**
 * @brief Escribe un mensaje en el canal de salida serie del ESP32.
 *
 * @param msg Mensaje a imprimir. Si es NULL no realiza ninguna acción.
 */
extern "C" void platform_log(const char* msg) {
    if (msg == 0) {
        return;
    }

    Serial.println(msg);
}

/**
 * @brief Suspende la ejecución por un número de milisegundos.
 *
 * @param ms Tiempo en milisegundos; si ms <= 0 no hace nada.
 */
extern "C" void platform_delay_ms(int ms) {
    if (ms <= 0) return;
    delay(ms);
}

/**
 * @brief Actualiza la dirección del canal y notifica al LED de estado.
 *
 * @param direction Nueva dirección del canal.
 */
extern "C" void platform_set_canal_direction(int direction) {
   g_platform_canal_direction = direction;
   platform_status_led_set_canal_direction(direction);
}

/**
 * @brief Devuelve la dirección del canal actualmente almacenada.
 *
 * @return int Dirección actual del canal.
 */
extern "C" int platform_get_canal_direction(void) {
    return g_platform_canal_direction;
}