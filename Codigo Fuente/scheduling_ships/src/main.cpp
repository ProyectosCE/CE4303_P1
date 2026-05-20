#include <Arduino.h>

extern "C" {
    #include "os/app.h"
    #include "platform/interface.h"
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    platform_filesystem_init();

    app_init();
}

void loop() {
    app_loop();
}