#include "app.h"
#include "ship.h"
#include "canal.h"
#include "../platform/interface.h"

#define CANAL_LENGTH 100

static canal_t canal;
static ship_t ship1;

void app_init() {
    platform_log(" INIT APP ");

    canal_init(&canal, CANAL_LENGTH);

    ship1 = ship_create(1, DIR_LEFT, 2, 10, CANAL_LENGTH);

    ship_print(&ship1);
}

void app_loop() {
    // Si el canal está libre, intentar meter el barco
    if (canal_is_free(&canal) && ship1.state != STATE_DONE) {
        canal_try_enter(&canal, &ship1);
    }

    // Avanzar tiempo
    canal_update(&canal);

    platform_delay_ms(1000);
}