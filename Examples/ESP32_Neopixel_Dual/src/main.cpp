#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#define PIN1        4  
#define PIN2        5  
#define NUMPIXELS   4  

Adafruit_NeoPixel pixels1(NUMPIXELS, PIN1, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel pixels2(NUMPIXELS, PIN2, NEO_GRB + NEO_KHZ800);

void setup() {
  pixels1.begin();
  pixels2.begin();
  pixels1.show();
  pixels2.show();
}

void loop() {
  pixels1.clear(); 
  pixels1.setPixelColor(0, pixels1.Color(0, 15, 0));
  pixels1.setPixelColor(1, pixels1.Color(15, 0, 0));
  pixels1.setPixelColor(2, pixels1.Color(0, 0, 15));
  pixels1.setPixelColor(3, pixels1.Color(15, 15, 15));
  pixels1.show(); 

  pixels2.clear();
  pixels2.setPixelColor(0, pixels2.Color(15, 15, 15));
  pixels2.setPixelColor(1, pixels2.Color(0, 0, 15));
  pixels2.setPixelColor(2, pixels2.Color(15, 0, 0));
  pixels2.setPixelColor(3, pixels2.Color(0, 15, 0));
  pixels2.show(); 

  delay(500);
}