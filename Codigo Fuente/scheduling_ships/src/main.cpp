#include <Arduino.h>

extern "C" {
    #include "os/app.h"
    #include "io/io_task.h"
    #include "platform/interface.h"
}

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

        io_task_start(50);
        platform_ultrasonic_start();
    }
}

void loop() {
    static int io_stopped = 0;

    if (!app_is_done()) {
        app_loop();
        return;
    }

    if (!io_stopped) {
        io_task_stop();
        io_stopped = 1;
    }

    delay(1000);
}