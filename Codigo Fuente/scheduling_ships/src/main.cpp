#include <Arduino.h>

extern "C" {
    #include "os/app.h"
    #include "io/io_task.h"
    #include "platform/interface.h"
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    platform_filesystem_init();

    if (app_init()) {
        io_task_start(250);
    }
}

void loop() {
    app_loop();
}