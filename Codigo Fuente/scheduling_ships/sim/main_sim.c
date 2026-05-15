#include "os/app.h"
#include "os/os_log.h"

#ifndef PC_SIM_MAX_TICKS
#define PC_SIM_MAX_TICKS 100000
#endif

int main(void) {
    app_init();

    int loops = 0;

    while (!app_is_done() && loops < PC_SIM_MAX_TICKS) {
        app_loop();
        loops++;
    }

    if (app_is_done()) {
        os_log("PC_SIM: simulación terminada correctamente");
        return 0;
    }

    os_log("PC_SIM: simulación abortada por límite de ticks");
    return 1;
}