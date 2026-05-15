#ifndef OS_CANAL_H
#define OS_CANAL_H

#include "os/ship_thread.h"
#include "os/flow_control.h"

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CANAL_MAX_CELLS
#define CANAL_MAX_CELLS 128
#endif

typedef struct {
    int length;

    /*
     * Estado lógico de ejecución.
     * Esto NO significa que el canal esté vacío físicamente.
     * Solo indica si hay un barco usando el slice actual de CPU.
     */
    int has_running;
    ship_thread_t* running;

    /*
     * Estado físico del canal:
     * - dirección activa
     * - barcos dentro
     * - política Equidad/Letrero/Tico
     */
    flow_control_t flow;

    /*
     * Celdas físicas del canal.
     * -1 significa vacío.
     * Otro valor significa id del barco.
     */
    int cells[CANAL_MAX_CELLS];

#if defined(ARDUINO)
    SemaphoreHandle_t cell_mutex[CANAL_MAX_CELLS];
#endif
} canal_t;

void canal_init(canal_t* canal, int length);

int canal_try_enter(canal_t* canal, ship_thread_t* ship_thread);

int canal_step_ship(canal_t* canal, ship_thread_t* ship_thread);
int canal_avanzar_una_pos(canal_t* canal, ship_thread_t* ship_thread);

int canal_can_advance(canal_t* canal, const ship_thread_t* ship_thread);
int canal_blocker_id(canal_t* canal, const ship_thread_t* ship_thread);

ship_thread_t* canal_remove_current(canal_t* canal);
ship_thread_t* canal_update(canal_t* canal);

int canal_is_free(canal_t* canal);

void canal_lock_all_cells(canal_t* canal);
void canal_unlock_all_cells(canal_t* canal);

#ifdef __cplusplus
}
#endif

#endif