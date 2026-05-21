/**
 * @file platform_esp32_serialcomm.cpp
 * @brief Implementación de la comunicación serial en ESP32 con búfer de recepción.
 *
 * Proporciona inicialización, envío y lectura de líneas completas via Serial.
 * La lectura es no bloqueante y acumula caracteres hasta encontrar una nueva línea.
 */

#include <Arduino.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <string.h>

extern "C" {
    #include "../interface.h"
}

#ifndef PLATFORM_SERIALCOMM_RX_MAX
#define PLATFORM_SERIALCOMM_RX_MAX 512
#endif

/**
 * @brief Indica si el subsistema serial fue inicializado.
 */
static int g_serialcomm_initialized = 0;

/**
 * @brief Mutex para proteger accesos concurrentes a Serial y al buffer.
 */
static SemaphoreHandle_t g_serialcomm_mutex = 0;

/**
 * @brief Buffer temporal de recepción de la línea actual.
 */
static char g_serialcomm_rx_buffer[PLATFORM_SERIALCOMM_RX_MAX];
static int g_serialcomm_rx_len = 0;

/**
 * @brief Crea el mutex la primera vez que se requiere.
 */
static void serialcomm_mutex_init_once(void) {
    if (g_serialcomm_mutex == 0) {
        g_serialcomm_mutex = xSemaphoreCreateMutex();
    }
}

/**
 * @brief Inicializa la capa de comunicación serial del platform.
 *
 * Prepara el mutex y el buffer de recepción. Es idempotente.
 */
extern "C" void platform_serialcomm_init(void) {
    if (g_serialcomm_initialized) {
        return;
    }

    serialcomm_mutex_init_once();

    g_serialcomm_rx_len = 0;
    g_serialcomm_initialized = 1;

    platform_log("SERIAL_COMM: platform initialized");
}

/**
 * @brief Envía una línea por la interfaz Serial de forma protegida por mutex.
 *
 * @param line Cadena a enviar. Si es NULL no se envía nada.
 * @return int 1 si se envió, 0 si no había contenido.
 */
extern "C" int platform_serialcomm_write_line(
    const char* line
) {
    if (line == 0) {
        return 0;
    }

    if (!g_serialcomm_initialized) {
        platform_serialcomm_init();
    }

    if (g_serialcomm_mutex != 0) {
        xSemaphoreTake(g_serialcomm_mutex, portMAX_DELAY);
    }

    Serial.println(line);

    if (g_serialcomm_mutex != 0) {
        xSemaphoreGive(g_serialcomm_mutex);
    }

    return 1;
}

/**
 * @brief Lee una línea completa desde Serial de forma no bloqueante.
 *
 * Acumula caracteres en un buffer intermedio hasta recibir '\n'. Se descartan
 * retornos de carro '\r'. Si la línea supera el tamaño máximo se descarta
 * completamente para evitar procesar JSON parcial.
 *
 * @param out Buffer de salida donde se copia la línea completa.
 * @param out_len Tamaño del buffer de salida.
 * @return int 1 si se entregó una línea completa, 0 si no había línea disponible.
 */
extern "C" int platform_serialcomm_read_line(
    char* out,
    int out_len
) {
    if (out == 0 || out_len <= 1) {
        return 0;
    }

    if (!g_serialcomm_initialized) {
        platform_serialcomm_init();
    }

    while (Serial.available() > 0) {
        int raw = Serial.read();

        if (raw < 0) {
            break;
        }

        char c = (char)raw;

        if (c == '\r') {
            continue;
        }

        if (c == '\n') {
            if (g_serialcomm_rx_len <= 0) {
                continue;
            }

            int copy_len = g_serialcomm_rx_len;

            if (copy_len > out_len - 1) {
                copy_len = out_len - 1;
            }

            memcpy(
                out,
                g_serialcomm_rx_buffer,
                (size_t)copy_len
            );

            out[copy_len] = '\0';

            g_serialcomm_rx_len = 0;

            return 1;
        }

        if (g_serialcomm_rx_len < PLATFORM_SERIALCOMM_RX_MAX - 1) {
            g_serialcomm_rx_buffer[g_serialcomm_rx_len++] = c;
            g_serialcomm_rx_buffer[g_serialcomm_rx_len] = '\0';
        } else {
            /*
             * Línea demasiado larga: se descarta para no procesar JSON roto.
             */
            g_serialcomm_rx_len = 0;
        }
    }

    return 0;
}