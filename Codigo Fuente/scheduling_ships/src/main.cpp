#include <Arduino.h>

extern "C" {
    #include "os/app.h"
    #include "io/io_task.h"
    #include "platform/interface.h"
}

static int g_system_started = 0;
static int g_system_shutdown_done = 0;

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

            g_system_shutdown_done = 1;
        }

        delay(1000);
        return;
    }

    app_loop();
}