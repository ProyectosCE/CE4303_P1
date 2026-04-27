#include <Arduino.h>

extern "C" {
    #include "mylib.h"
}

// extern "C"
extern "C" void arduino_print(const char* msg) {
    Serial.println(msg);
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    Serial.println("Inicio desde Arduino");

    saludar();
}

void loop() {
    delay(1000);
}