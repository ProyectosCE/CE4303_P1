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

#ifndef CANAL_MAX_ACTIVE
#define CANAL_MAX_ACTIVE 14
#endif

typedef struct {
    int length;

    /*
     * Estado físico del canal.
     * active_count indica cuántos barcos están dentro del canal.
     * active_direction indica el sentido actual del canal:
     * - DIR_LEFT_TO_RIGHT
     * - DIR_RIGHT_TO_LEFT
     * - FLOW_DIR_NONE si está vacío
     */
    int active_count;
    int active_direction;
    ship_thread_t* active[CANAL_MAX_ACTIVE];

    /*
     * Compatibilidad temporal con el diseño anterior.
     *
     * Ya NO debe usarse para decidir si puede entrar otro barco.
     * Solo queda para código viejo que todavía consulta canal.running.
     */
    int has_running;
    ship_thread_t* running;

    /*
     * Política de flujo:
     * - modo_equidad
     * - modo_letrero
     * - modo_tico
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

void canal_init(
    canal_t* canal,
    int length,
    flow_policy_t flow_policy
);

int canal_can_accept(
    canal_t* canal,
    ship_thread_t* ship_thread
);

int canal_try_enter(
    canal_t* canal,
    ship_thread_t* ship_thread
);

int canal_step_ship(
    canal_t* canal,
    ship_thread_t* ship_thread
);

int canal_avanzar_una_pos(
    canal_t* canal,
    ship_thread_t* ship_thread
);

int canal_can_advance(
    canal_t* canal,
    const ship_thread_t* ship_thread
);

int canal_blocker_id(
    canal_t* canal,
    const ship_thread_t* ship_thread
);

int canal_active_count(
    const canal_t* canal
);

/**
 * @brief Obtiene el sentido actual del canal.
 *
 * @return DIR_LEFT_TO_RIGHT, DIR_RIGHT_TO_LEFT, o FLOW_DIR_NONE si está vacío
 *         o si canal es NULL.
 */
int canal_get_active_direction(
    const canal_t* canal
);

ship_thread_t* canal_active_at(
    const canal_t* canal,
    int index
);

void canal_sort_active_front_to_back(
    canal_t* canal
);

int canal_collect_finished(
    canal_t* canal,
    ship_thread_t** finished,
    int max_finished
);

int canal_is_free(
    canal_t* canal
);

void canal_lock_all_cells(
    canal_t* canal
);

void canal_unlock_all_cells(
    canal_t* canal
);

int canal_try_enter_new(
    canal_t* canal,
    ship_thread_t* ship_thread,
    int now_ticks
);

int canal_try_restore_ship(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks
);


int canal_suspend_ship(
    canal_t* canal,
    ship_thread_t* ship_thread,
    int now_ticks,
    const char* reason
);


/*
 * Funciones legacy.
 * Se pueden mantener temporalmente mientras se refactoriza app.c
 * y ship_dispatcher.c, pero ya no deben controlar el flujo principal.
 */
ship_thread_t* canal_remove_current(
    canal_t* canal
);

ship_thread_t* canal_update(
    canal_t* canal
);

#ifdef __cplusplus
}
#endif

#endif