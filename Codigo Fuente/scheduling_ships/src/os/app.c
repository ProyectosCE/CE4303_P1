#include "app.h"
#include "ship.h"
#include "pcb.h"
#include "canal.h"
#include "scheduler.h"
#include "../platform/interface.h"

#define CANAL_LENGTH 100

#define POLICY SCHED_SRTN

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

    /*for (int i = 0; i < 4; i++) {
        scheduler_add(&pcbs[i]);
        ship_print(&ships[i]);
    }*/

    // Solo agregamos los primeros 2 para simular arribos posteriores
    scheduler_add(&pcbs[0]);
    ship_print(&ships[0]);
    scheduler_add(&pcbs[1]);
    ship_print(&ships[1]);
}

void app_loop() {

    static int tick = 0;

    // SIMULACIÓN DE ARRIBOS
    // En t=0 ya agregaste algunos en app_init (ej: pcbs[0], pcbs[1])

    if (tick == 3) {
        platform_log("ARRIVAL: Ship 3");
        scheduler_add(&pcbs[2]); // corto
    }

    if (tick == 5) {
        platform_log("ARRIVAL: Ship 4");
        scheduler_add(&pcbs[3]);
    }

    // CASO 1: canal ocupado -> evaluar preemption
    if (!canal_is_free(&canal)) {

        pcb_t* current = canal.current;
        pcb_t* best = scheduler_peek_best();

        if (best != 0 && current != 0) {

            int should_preempt = 0;

            switch (POLICY) {

                case SCHED_PRIORITY:
                    if (best->ship.priority > current->ship.priority) {
                        should_preempt = 1;
                    }
                    break;

                case SCHED_SRTN:
                    if (best->remaining_time < current->remaining_time) {
                        should_preempt = 1;
                    }
                    break;

                case SCHED_FIFO:
                case SCHED_SJF:
                    // No preemptivos
                    should_preempt = 0;
                    break;

                default:
                    break;
            }

            if (should_preempt) {

                platform_log("PREEMPTION");

                pcb_t* old = canal_remove_current(&canal);

                if (old != 0) {
                    scheduler_add(old);
                }

                pcb_t* next = scheduler_select_next();

                if (next != 0) {
                    canal_try_enter(&canal, next);
                }
            }
        }
    }

    // CASO 2: canal libre
    else {

        pcb_t* next = scheduler_select_next();

        if (next != 0) {
            canal_try_enter(&canal, next);
        }
    }

    // avanzar tiempo
    canal_update(&canal);
    tick++;
    platform_delay_ms(1000);
}