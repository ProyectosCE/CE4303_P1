#include <Arduino.h>

/**
 * @file platform_esp32.cpp
 * @brief Implementación ESP32 de la interfaz de plataforma.
 *
 * @details
 * Expone funciones C (`extern "C"`) para ser llamadas desde el OS (C puro).
 */

extern "C" {
    #include "../interface.h"
}

extern "C" void platform_log(const char* msg) {
    Serial.println(msg);
}

extern "C" void platform_delay_ms(int ms) {
    delay(ms);
}