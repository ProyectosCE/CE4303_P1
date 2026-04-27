#include <Arduino.h>

extern "C" {
    #include "../interface.h"
}

extern "C" void platform_log(const char* msg) {
    Serial.println(msg);
}

extern "C" void platform_delay_ms(int ms) {
    delay(ms);
}