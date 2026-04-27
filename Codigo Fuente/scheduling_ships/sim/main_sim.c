#include "../src/os/app.h"

int main() {
    app_init();

    while (1) {
        app_loop();
    }

    return 0;
}