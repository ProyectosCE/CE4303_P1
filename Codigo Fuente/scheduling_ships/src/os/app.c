#include "app.h"
#include "ship.h"
#include "../platform/interface.h"

#define CANAL_LENGTH 100

void app_init() {
    platform_log(" INIT APP ");

    ship_t s1 = ship_create(1, DIR_LEFT, 2, 10, CANAL_LENGTH);
    ship_t s2 = ship_create(2, DIR_RIGHT, 1, 5, CANAL_LENGTH);
    ship_t s3 = ship_create(3, DIR_LEFT, 3, 20, CANAL_LENGTH);

    ship_print(&s1);
    ship_print(&s2);
    ship_print(&s3);
}

void app_loop() {
    platform_delay_ms(2000);
}