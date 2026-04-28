#include "app.h"
#include "ship.h"
#include "canal.h"
#include "scheduler.h"
#include "../platform/interface.h"

#define CANAL_LENGTH 100

// Cambiar aquí:
// SCHED_FIFO
// SCHED_PRIORITY
#define POLICY SCHED_PRIORITY

static canal_t canal;
static ship_t ships[4];

void app_init() {
    platform_log("INIT APP (Scheduler)");

    canal_init(&canal, CANAL_LENGTH);
    scheduler_init(POLICY);

    ships[0] = ship_create(1, DIR_LEFT, 2, 10, CANAL_LENGTH);
    ships[1] = ship_create(2, DIR_RIGHT, 1, 5, CANAL_LENGTH);
    ships[2] = ship_create(3, DIR_LEFT, 3, 20, CANAL_LENGTH);
    ships[3] = ship_create(4, DIR_RIGHT, 2, 8, CANAL_LENGTH);

    for (int i = 0; i < 4; i++) {
        scheduler_add_ship(&ships[i]);
        ship_print(&ships[i]);
    }
}

void app_loop() {

    if (canal_is_free(&canal)) {

        ship_t* next = scheduler_next();

        if (next != 0) {
            canal_try_enter(&canal, next);
        }
    }

    canal_update(&canal);

    platform_delay_ms(1000);
}