// main_sim.c - Simulation entry point
// This file provides a main function for simulating the application in a non-embedded environment.
// It calls the same app_init() and app_loop() functions as the embedded version, allowing for testing and development without needing the actual hardware.
#include "../src/os/app.h"

int main() {
    app_init();

    while (1) {
        app_loop();
    }

    return 0;
}