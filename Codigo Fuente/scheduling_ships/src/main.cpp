#include <Arduino.h>

extern "C" {
    #include "os/app.h"
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    app_init();
}

void loop() {
    app_loop();
}