#include <Adafruit_NeoPixel.h>

#define PIN1        6 // Pin donde conectaste el DIN
#define PIN2       5
#define NUMPIXELS  4 // Número de LEDs

Adafruit_NeoPixel pixels1(NUMPIXELS, PIN1, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel pixels2(NUMPIXELS, PIN2, NEO_GRB + NEO_KHZ800);

void setup() {
  pixels1.begin(); // Inicializa la tira
  pixels2.begin();
}

void loop() {
  pixels1.clear(); 
  // Encender el primer LED en color verde
  pixels1.setPixelColor(0, pixels1.Color(0, 15, 0));
  pixels1.setPixelColor(1, pixels1.Color(15, 0, 0));
  pixels1.setPixelColor(2, pixels1.Color(0, 0, 15));
  pixels1.setPixelColor(3, pixels1.Color(15, 15, 15));
  pixels1.show(); // Envía los datos a la tira
  pixels1.clear(); 
  // Encender el primer LED en color verde
  pixels2.clear();
  pixels2.setPixelColor(0, pixels2.Color(15, 15, 15));
  pixels2.setPixelColor(1, pixels2.Color(0, 0, 15));
  pixels2.setPixelColor(2, pixels2.Color(15, 0, 0));
  pixels2.setPixelColor(3, pixels2.Color(0, 15, 0));
  pixels2.show(); // Envía los datos a la tira
  pixels2.clear();
  delay(500);
}