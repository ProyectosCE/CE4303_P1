#include <Arduino.h>

extern "C" {
    #include "../interface.h"
}

static volatile int g_platform_canal_direction = -1;

extern "C" void platform_log(const char* msg) {
    if (msg == 0) {
        return;
    }

    Serial.println(msg);
}

extern "C" void platform_delay_ms(int ms) {
    if (ms <= 0) return;
    delay(ms);
}

extern "C" void platform_set_canal_direction(int direction) {
   g_platform_canal_direction = direction;
   platform_status_led_set_canal_direction(direction);
}

extern "C" int platform_get_canal_direction(void) {
    return g_platform_canal_direction;
}