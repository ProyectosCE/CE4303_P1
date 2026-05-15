#include <Adafruit_NeoPixel.h>

// Definir los pines compatibles con ESP32 
#define PIN1        4  // Se conecta al A1 del Shifter 
#define PIN2        5  // Se conecta al A2 del Shifter 
#define NUMPIXELS   4  // Cantidad de LEDs por tira

// Inicializar los objetos para el ESP32
Adafruit_NeoPixel pixels1(NUMPIXELS, PIN1, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel pixels2(NUMPIXELS, PIN2, NEO_GRB + NEO_KHZ800);

void setup() {
  pixels1.begin(); // Inicializa la tira 1
  pixels2.begin(); // Inicializa la tira 2
  
  // Apagar todo al iniciar para evitar basura en los LEDs
  pixels1.show();
  pixels2.show();
}

void loop() {
  // TIRA 1
  pixels1.clear(); 
  pixels1.setPixelColor(0, pixels1.Color(0, 15, 0));   // Verde tenue
  pixels1.setPixelColor(1, pixels1.Color(15, 0, 0));   // Rojo tenue
  pixels1.setPixelColor(2, pixels1.Color(0, 0, 15));   // Azul tenue
  pixels1.setPixelColor(3, pixels1.Color(15, 15, 15)); // Blanco tenue
  pixels1.show(); 

  // TIRA 2
  pixels2.clear();
  pixels2.setPixelColor(0, pixels2.Color(15, 15, 15)); // Blanco tenue
  pixels2.setPixelColor(1, pixels2.Color(0, 0, 15));   // Azul tenue
  pixels2.setPixelColor(2, pixels2.Color(15, 0, 0));   // Rojo tenue
  pixels2.setPixelColor(3, pixels2.Color(0, 15, 0));   // Verde tenue
  pixels2.show(); 

  // Espera medio segundo antes de la siguiente actualización
  delay(500);
}