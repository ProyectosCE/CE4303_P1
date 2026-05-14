#include <Arduino.h>

/**
 * @file main.cpp
 * @brief Entry point para ESP32 (Arduino framework).
 *
 * @details
 * - `setup()` inicializa Serial y llama `app_init()`.
 * - `loop()` ejecuta la lógica por ticks llamando `app_loop()`.
 */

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