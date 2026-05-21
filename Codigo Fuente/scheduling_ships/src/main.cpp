/**
 * @file main.cpp
 * @brief Punto de entrada principal para la ejecución en plataforma Arduino/ESP32.
 */

#include <Arduino.h>

extern "C" {
    #include "os/app.h"
    #include "io/io_task.h"
    #include "platform/interface.h"
}

/**
 * @brief Indica si el sistema ya completó su fase de arranque.
 */
static int g_system_started = 0;

/**
 * @brief Evita ejecutar la secuencia de apagado más de una vez.
 */
static int g_system_shutdown_done = 0;

/**
 * @brief Inicializa el hardware, la aplicación y la tarea de E/S en el dispositivo.
 *
 * La secuencia configura el arranque visual, carga el sistema de archivos,
 * inicializa la aplicación y deja activa la tarea periódica de E/S que mantiene
 * sincronizados los snapshots, la comunicación serial y las salidas visuales.
 */
void setup() {
    Serial.begin(115200);
    delay(2000);

    platform_test_hw_init_output();

    platform_oled_show_boot_message(
        "Leyendo",
        "configuracion...",
        ""
    );

    platform_filesystem_init();

    if (app_init()) {
        platform_oled_show_boot_message(
            "Cargado",
            "con exito",
            ""
        );

        platform_status_led_start_runtime();

        delay(800);

        /*
         * IMPORTANTE:
         * io_task NO se debe detener cuando se acaban los barcos.
         * io_task es quien mantiene vivos:
         *   - serial bidireccional
         *   - snapshots
         *   - LEDs
         *   - OLED
         */
        io_task_start(50);

        platform_ultrasonic_start();

        g_system_started = 1;
    }
}

/**
 * @brief Bucle principal de Arduino.
 *
 * Atiende primero el estado de arranque, luego la solicitud de apagado y,
 * si el sistema continúa activo, delega el avance de la simulación a @ref app_loop.
 */
void loop() {
    if (!g_system_started) {
        delay(1000);
        return;
    }

    if (app_shutdown_requested()) {
        if (!g_system_shutdown_done) {
            /*
             * Primero se detienen productores/actualizadores.
             */
            platform_ultrasonic_stop();

            io_task_stop();

            /*
             * Ahora sí se imprime mensaje final.
             * Como io_task ya está detenido, nadie lo sobrescribe.
             */
            platform_oled_show_boot_message(
                "Ejecucion",
                "terminada",
                "por ui"
            );

            app_destroy();

            // Se marca el apagado como completado para evitar repetir la secuencia.
            g_system_shutdown_done = 1;
        }

        delay(1000);
        return;
    }

    // Mientras no haya apagado solicitado, la simulación avanza por ticks.
    app_loop();
}