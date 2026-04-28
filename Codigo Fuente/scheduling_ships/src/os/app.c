#include "app.h"
#include "ship.h"
#include "canal.h"
#include "queue.h"
#include "../platform/interface.h"

#define CANAL_LENGTH 100

static canal_t canal;
static queue_t queue;

// Barcos
static ship_t ships[3];

void app_init() {
    platform_log("INIT APP (FCFS)");

    canal_init(&canal, CANAL_LENGTH);
    queue_init(&queue);

    // Crear barcos
    ships[0] = ship_create(1, DIR_LEFT, 2, 10, CANAL_LENGTH);
    ships[1] = ship_create(2, DIR_RIGHT, 1, 5, CANAL_LENGTH);
    ships[2] = ship_create(3, DIR_LEFT, 3, 20, CANAL_LENGTH);

    // Meterlos en la cola (orden de llegada)
    for (int i = 0; i < 3; i++) {
        queue_enqueue(&queue, &ships[i]);
        ship_print(&ships[i]);
    }
}

void app_loop() {

    // Si el canal está libre -> sacar de la cola
    if (canal_is_free(&canal)) {

        ship_t* next = queue_dequeue(&queue);

        if (next != 0) {
            canal_try_enter(&canal, next);
        }
    }

    // Avanzar canal
    canal_update(&canal);

    platform_delay_ms(1000);
}