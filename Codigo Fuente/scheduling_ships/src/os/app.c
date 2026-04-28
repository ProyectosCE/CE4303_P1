#include "app.h"
#include "ship.h"
#include "pcb.h"
#include "canal.h"
#include "scheduler.h"
#include "../platform/interface.h"

#define CANAL_LENGTH 100

#define POLICY SCHED_FIFO

static canal_t canal;
static pcb_t pcbs[4];
static ship_t ships[4];

void app_init() {
    platform_log("INIT APP (PCB + Scheduler)");

    canal_init(&canal, CANAL_LENGTH);
    scheduler_init(POLICY);

    ships[0] = ship_create(1, DIR_LEFT, 2, 10, CANAL_LENGTH);
    ships[1] = ship_create(2, DIR_RIGHT, 1, 5, CANAL_LENGTH);
    ships[2] = ship_create(3, DIR_LEFT, 3, 20, CANAL_LENGTH);
    ships[3] = ship_create(4, DIR_RIGHT, 2, 8, CANAL_LENGTH);

    // arrival_time y deadline (ejemplo simple)
    pcbs[0] = pcb_create(&ships[0], 0, 50);
    pcbs[1] = pcb_create(&ships[1], 1, 40);
    pcbs[2] = pcb_create(&ships[2], 2, 30);
    pcbs[3] = pcb_create(&ships[3], 3, 60);

    for (int i = 0; i < 4; i++) {
        scheduler_add(&pcbs[i]);
        ship_print(&ships[i]);
    }
}

void app_loop() {

    if (canal_is_free(&canal)) {

        pcb_t* next = scheduler_select_next();

        if (next != 0) {
            canal_try_enter(&canal, next);
        }
    }

    canal_update(&canal);

    platform_delay_ms(1000);
}