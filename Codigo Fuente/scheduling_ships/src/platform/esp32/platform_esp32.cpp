#include <Arduino.h>
#include <string.h>

#if defined(APP_CONFIG_SOURCE_SPIFFS)
    #include <FS.h>
    #include <SPIFFS.h>
#elif defined(APP_CONFIG_SOURCE_LITTLEFS)
    #include <FS.h>
    #include <LittleFS.h>
#endif

/**
 * @file platform_esp32.cpp
 * @brief Implementación ESP32 de la interfaz de plataforma.
 *
 * @details
 * Expone funciones C (`extern "C"`) para ser llamadas desde el OS (C puro).
 */

extern "C" {
    #include "../interface.h"
    extern const char g_app_config_ini[];
    extern const unsigned int g_app_config_ini_len;
}

extern "C" void platform_log(const char* msg) {
    Serial.println(msg);
}

extern "C" void platform_delay_ms(int ms) {
    delay(ms);
}

extern "C" int platform_read_text_file(const char* path, char* out, int out_len) {
    if (path == 0 || out == 0 || out_len <= 1) return -1;

#if defined(APP_CONFIG_SOURCE_SPIFFS)
    if (!SPIFFS.begin(true)) return -1;
    File f = SPIFFS.open(path, "r");
    if (!f) return -1;

    int total = 0;
    while (f.available() && total < (out_len - 1)) {
        int c = f.read();
        if (c < 0) break;
        out[total++] = (char)c;
    }
    out[total] = '\0';
    f.close();
    return total;
#elif defined(APP_CONFIG_SOURCE_LITTLEFS)
    if (!LittleFS.begin(true)) return -1;
    File f = LittleFS.open(path, "r");
    if (!f) return -1;

    int total = 0;
    while (f.available() && total < (out_len - 1)) {
        int c = f.read();
        if (c < 0) break;
        out[total++] = (char)c;
    }
    out[total] = '\0';
    f.close();
    return total;
#else
    unsigned int n = g_app_config_ini_len;
    if (n > (unsigned int)(out_len - 1)) {
        n = (unsigned int)(out_len - 1);
    }
    memcpy(out, g_app_config_ini, n);
    out[n] = '\0';
    return (int)n;
#endif
}