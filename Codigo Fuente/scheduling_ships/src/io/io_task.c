#include "io/io_task.h"

#include "io/io_snapshot.h"
#include "io/leds_cola.h"
#include "io/oled_canal.h"
#include "io/io_serial_comm.h"

#include <string.h>

#include "os/app.h"
#include "os/os_log.h"
#include "os/os_sync.h"

/**
 * @file io_task.c
 * @brief Tarea de E/S: actualiza LEDs, OLED y maneja comunicación serial.
 *
 * Esta unidad arranca una tarea (FreeRTOS o pthread según la plataforma)
 * que periódicamente obtiene un snapshot desde la capa `app` y actualiza los
 * subsistemas de salida: `leds_cola`, `oled_canal` y `io_serial_comm`.
 *
 * La tarea usa buffers y funciones idempotentes para inicializaciones.
 */

#if defined(ARDUINO)

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static TaskHandle_t g_io_task_handle = 0;

#else

#include <pthread.h>

static pthread_t g_io_thread;

#endif

#ifndef IO_TASK_STACK_BYTES
#define IO_TASK_STACK_BYTES 12288
#endif

/**
 * @brief Indica si la tarea de E/S está corriendo (0/1).
 *
 * Variable volátil ya que puede ser modificada desde distintas tareas/threads.
 */
static volatile int g_io_task_running = 0;

/**
 * @brief Intervalo (ms) entre iteraciones de la tarea de E/S.
 */
static int g_io_interval_ms = 250;

/**
 * @brief Divisor para actualizar OLED con menor frecuencia que los LEDs.
 */
static int g_oled_divider = 0;

#if defined(ARDUINO)
static void io_task_main(void* arg)
#else
static void* io_task_main(void* arg)
#endif
{
    (void)arg;

    /* Inicializaciones idempotentes de subsistemas de E/S. */
    leds_cola_init();
    oled_canal_init();
    io_serial_comm_init();

    /* Bucle principal: obtiene snapshot y actualiza subsistemas. */
    while (g_io_task_running) {
        io_snapshot_t snapshot;
        memset(&snapshot, 0, sizeof(snapshot));

        /* Copia un snapshot consistente desde la capa app. */
        if (app_copy_io_snapshot(&snapshot)) {
            /* Actualiza la representación de las colas en los LEDs. */
            leds_cola_update(&snapshot.cola_leds);

            /* Actualizamos OLED a la mitad de la frecuencia de los LEDs. */
            g_oled_divider++;

            if (g_oled_divider >= 2) {
                oled_canal_update(&snapshot.canal_oled);
                g_oled_divider = 0;
            }

            /* Envía snapshot por serial y procesa comandos pendientes. */
            io_serial_comm_update(&snapshot);
        }

        /* Espera el intervalo configurado antes de la siguiente iteración. */
        os_sync_sleep_ms(g_io_interval_ms);
    }

#if defined(ARDUINO)
    g_io_task_handle = 0;
    vTaskDelete(0);
#else
    return 0;
#endif
}

/**
 * @brief Inicia la tarea de E/S con el intervalo indicado (ms).
 *
 * - Si `interval_ms` > 0 sobrescribe el intervalo por defecto.
 * - Crea la tarea para la plataforma correspondiente (FreeRTOS o pthread).
 * - Retorna 1 si la tarea queda corriendo, 0 en caso de error.
 *
 * @param interval_ms Intervalo de ejecución en milisegundos.
 * @return 1 si la tarea queda corriendo, 0 en caso de error.
 */
int io_task_start(int interval_ms) {
    if (g_io_task_running) {
        return 1;
    }

    if (interval_ms > 0) {
        g_io_interval_ms = interval_ms;
    }

    g_oled_divider = 0;
    g_io_task_running = 1;

#if defined(ARDUINO)

    BaseType_t ok = xTaskCreatePinnedToCore(
        io_task_main,
        "io_task",
        IO_TASK_STACK_BYTES,
        0,
        1,
        &g_io_task_handle,
        1
    );

    if (ok != pdPASS) {
        g_io_task_running = 0;
        os_log_error("IO_TASK: could not start FreeRTOS task");
        return 0;
    }

#else

    if (pthread_create(&g_io_thread, 0, io_task_main, 0) != 0) {
        g_io_task_running = 0;
        os_log_error("IO_TASK: could not start pthread");
        return 0;
    }

#endif

    os_log_info("IO_TASK: started interval_ms=%d", g_io_interval_ms);

    return 1;
}

/**
 * @brief Detiene la tarea de E/S y espera su finalización limpia.
 *
 * Marca `g_io_task_running = 0` y espera a que la tarea libere recursos.
 */
void io_task_stop(void) {
    if (!g_io_task_running) {
        return;
    }

    g_io_task_running = 0;

#if defined(ARDUINO)

    os_sync_sleep_ms(g_io_interval_ms + 10);

#else

    (void)pthread_join(g_io_thread, 0);

#endif

    os_log_info("IO_TASK: stopped");
}

/**
 * @brief Indica si la tarea de E/S está actualmente en ejecución.
 *
 * @return int 1 si la tarea está activa, 0 si no.
 */
int io_task_is_running(void) {
    return g_io_task_running;
}