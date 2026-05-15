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
    #include "platform/interface.h"
}

/**
 * @brief Inicialización Arduino: Serial, FS y `app_init()` (scheduler + hilos de barcos).
 */
void setup() {
    Serial.begin(115200);
    delay(2000);

    platform_filesystem_init();
    app_init();
}

/**
 * @brief Un tick por iteración; dentro se calendariza y se despiertan vTasks de barcos.
 */
void loop() {
    app_loop();
}