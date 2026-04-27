#include "app.h"
#include "../platform/interface.h"

void app_init(void) {
    platform_log("App init");
}

void app_loop(void) {
    platform_log("App loop ejecutando...");
    platform_delay_ms(1000);
}