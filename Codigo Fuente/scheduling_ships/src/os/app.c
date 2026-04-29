#include "app.h"
#include "ship.h"
#include "pcb.h"
#include "canal.h"
#include "scheduler.h"
#include "dispatcher.h"
#include "../platform/interface.h"

#define CANAL_LENGTH 100

#define POLICY SHIP_SCHED_RR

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
    scheduler_submit(&pcbs[0], 0, 0);
    ship_print(&ships[0]);
    scheduler_submit(&pcbs[1], 0, 0);
    ship_print(&ships[1]);
}

void app_loop() {

    static int tick = 0;

    // SIMULACIÓN DE ARRIBOS
    if (tick == 3) {
        platform_log("ARRIVAL: Ship 3");
        scheduler_submit(&pcbs[2], tick, canal.current);
    }

    if (tick == 5) {
        platform_log("ARRIVAL: Ship 4");
        scheduler_submit(&pcbs[3], tick, canal.current);
    }

    // CASO 1: canal ocupado -> preemption por políticas (excepto RR)
    if (!canal_is_free(&canal) && canal.current != 0) {

        pcb_t* current = canal.current;
        int should_preempt = 0;

        switch (POLICY) {

            case SHIP_SCHED_PRIORITY: {
                pcb_t* best = scheduler_peek_best();
                if (best != 0 && best->ship.priority > current->ship.priority) {
                    should_preempt = 1;
                }
                break;
            }

            case SHIP_SCHED_SRTN: {
                pcb_t* best = scheduler_peek_best();
                if (best != 0 && best->remaining_time < current->remaining_time) {
                    should_preempt = 1;
                }
                break;
            }

            case SHIP_SCHED_EDF: {
                pcb_t* best = scheduler_peek_best();
                if (best != 0 && best->abs_deadline < current->abs_deadline) {
                    should_preempt = 1;
                }
                break;
            }

            case SHIP_SCHED_FIFO:
            case SHIP_SCHED_SJF:
            case SHIP_SCHED_RR:
            default:
                should_preempt = 0;
                break;
        }

        if (should_preempt) {
            platform_log("PREEMPTION");
            dispatcher_context_switch(&canal, POLICY);
        }
    }

    // CASO 2: canal libre -> despachar
    if (canal_is_free(&canal)) {
        dispatcher_dispatch_to_canal(&canal, scheduler_select_next(), POLICY);
    }

    // avanzar tiempo (1 tick)
    canal_update(&canal);

    // RR: consumir quantum exactamente 1 vez por tick y hacer context switch al llegar a 0
    if (POLICY == SHIP_SCHED_RR && !canal_is_free(&canal) && canal.current != 0) {

        if (canal.current->quantum > 0) {
            canal.current->quantum--;
        }

        if (canal.current->quantum == 0) {
            platform_log("PREEMPTION");
            dispatcher_context_switch(&canal, POLICY);
        }
    }

    tick++;
    platform_delay_ms(1000);
}