#include <Arduino.h>

void setup() {
    Serial.begin(115200);
    delay(2000);
    Serial.println("ESP32 listo");
}

void loop() {
    Serial.println("Loop corriendo...");
    delay(1000);
}