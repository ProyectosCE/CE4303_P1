#include "mylib.h"

// Declaramos función externa (definida en C++)
extern void arduino_print(const char* msg);

void saludar(void) {
    arduino_print("Hola desde C");
}