#include "os/canal.h"
#include "os/os_log.h"

#include <ul_thread.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

/**
 * @file canal.c
 * @brief Implementación del canal y ejecución simulada.
 */

void canal_init(canal_t* canal, int length) {
    if (canal == 0) return;

    canal->length = length;
    canal->has_running = 0;
    canal->running = 0;

    flow_control_init(
        &canal->flow,
        FLOW_POLICY_FAIRNESS
    );

    if (canal->length <= 0) {
        canal->length = 1;
    }

    if (canal->length > CANAL_MAX_CELLS) {
        canal->length = CANAL_MAX_CELLS;
    }

    for (int i = 0; i < CANAL_MAX_CELLS; i++) {
        canal->cells[i] = -1;
    }

#if defined(ARDUINO)
    for (int i = 0; i < CANAL_MAX_CELLS; i++) {
        if (canal->cell_mutex[i] == 0) {
            canal->cell_mutex[i] = xSemaphoreCreateMutex();
        }
    }
#endif
}

#if defined(ARDUINO)
static void canal_lock_cell(canal_t* canal, int pos) {
    if (canal == 0) return;
    if (pos < 0 || pos >= (int)(sizeof(canal->cell_mutex) / sizeof(canal->cell_mutex[0]))) return;
    if (canal->cell_mutex[pos] != 0) {
        xSemaphoreTake(canal->cell_mutex[pos], portMAX_DELAY);
    }
}

static void canal_unlock_cell(canal_t* canal, int pos) {
    if (canal == 0) return;
    if (pos < 0 || pos >= (int)(sizeof(canal->cell_mutex) / sizeof(canal->cell_mutex[0]))) return;
    if (canal->cell_mutex[pos] != 0) {
        xSemaphoreGive(canal->cell_mutex[pos]);
    }
}

static void canal_lock_two_cells_ordered(canal_t* canal, int a, int b) {
    if (a == b) {
        canal_lock_cell(canal, a);
        return;
    }
    int first = (a < b) ? a : b;
    int second = (a < b) ? b : a;
    canal_lock_cell(canal, first);
    canal_lock_cell(canal, second);
}

static void canal_unlock_two_cells_ordered(canal_t* canal, int a, int b) {
    if (a == b) {
        canal_unlock_cell(canal, a);
        return;
    }
    int first = (a < b) ? a : b;
    int second = (a < b) ? b : a;
    // Unlock en orden inverso por convención.
    canal_unlock_cell(canal, second);
    canal_unlock_cell(canal, first);
}
#endif

static int canal_pos_in_range(const canal_t* canal, int pos) {
    return (canal != 0 && pos >= 0 && pos < canal->length);
}

static int canal_entry_pos(const canal_t* canal, const ship_thread_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;
    return (pcb->ship.direction == DIR_RIGHT) ? 0 : (canal->length - 1);
}

static int canal_next_pos(const ship_thread_t* pcb, int pos) {
    if (pcb == 0) return pos;
    return (pcb->ship.direction == DIR_RIGHT) ? (pos + 1) : (pos - 1);
}

int canal_can_advance(canal_t* canal, const ship_thread_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;
    if (pcb->canal_pos < 0) return 0;
    if (!canal_pos_in_range(canal, pcb->canal_pos)) return 0;

    int current_pos = pcb->canal_pos;
    int next = canal_next_pos(pcb, current_pos);

    // Si el siguiente paso sale del canal, puede avanzar.
    if (!canal_pos_in_range(canal, next)) {
        return 1;
    }

#if defined(ARDUINO)
    canal_lock_two_cells_ordered(canal, current_pos, next);
#endif

    int can = 0;
    if (canal->cells[current_pos] == pcb->ship.id && canal->cells[next] == -1) {
        can = 1;
    }

#if defined(ARDUINO)
    canal_unlock_two_cells_ordered(canal, current_pos, next);
#endif

    return can;
}

int canal_blocker_id(canal_t* canal, const ship_thread_t* pcb) {
    if (canal == 0 || pcb == 0) return -1;
    if (pcb->canal_pos < 0) return -1;
    if (!canal_pos_in_range(canal, pcb->canal_pos)) return -1;

    int current_pos = pcb->canal_pos;
    int next = canal_next_pos(pcb, current_pos);
    if (!canal_pos_in_range(canal, next)) {
        return -1;
    }

#if defined(ARDUINO)
    canal_lock_two_cells_ordered(canal, current_pos, next);
#endif

    int id = -1;
    if (canal->cells[current_pos] == pcb->ship.id && canal->cells[next] != -1) {
        id = canal->cells[next];
    }

#if defined(ARDUINO)
    canal_unlock_two_cells_ordered(canal, current_pos, next);
#endif
    return id;
}

void canal_lock_all_cells(canal_t* canal) {
    if (canal == 0) return;
#if defined(ARDUINO)
    for (int i = 0; i < canal->length; i++) {
        canal_lock_cell(canal, i);
    }
#else
    (void)canal;
#endif
}

void canal_unlock_all_cells(canal_t* canal) {
    if (canal == 0) return;
#if defined(ARDUINO)
    for (int i = canal->length - 1; i >= 0; i--) {
        canal_unlock_cell(canal, i);
    }
#else
    (void)canal;
#endif
}

static int canal_place_if_needed(canal_t* canal, ship_thread_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;

    if (pcb->canal_pos >= 0) {
        if (canal_pos_in_range(canal, pcb->canal_pos) && canal->cells[pcb->canal_pos] == pcb->ship.id) {
            return 1;
        }
        return 0;
    }

    int entry = canal_entry_pos(canal, pcb);
    if (!canal_pos_in_range(canal, entry)) return 0;

#if defined(ARDUINO)
    canal_lock_cell(canal, entry);
#endif
    if (canal->cells[entry] != -1) {
#if defined(ARDUINO)
        canal_unlock_cell(canal, entry);
#endif
        return 0;
    }

    canal->cells[entry] = pcb->ship.id;
    pcb->canal_pos = entry;

#if defined(ARDUINO)
    canal_unlock_cell(canal, entry);
#endif
    return 1;
}

int canal_try_enter(canal_t* canal, ship_thread_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;

    /*
     * Si ya hay un barco usando el slice actual, no se puede despachar otro.
     */
    if (canal->has_running) {
        return 0;
    }

    /*
     * El flow_control decide si esa dirección puede entrar.
     */
    if (!flow_control_can_enter(&canal->flow, pcb->ship.direction)) {
        return 0;
    }

    int was_outside = (pcb->canal_pos < 0);

    /*
     * Si el barco ya estaba en una celda, no se vuelve a colocar.
     * Si aún no había entrado, intenta ocupar la celda de entrada.
     */
    if (!canal_place_if_needed(canal, pcb)) {
        return 0;
    }

    /*
     * Solo cuenta como entrada física si antes estaba fuera.
     */
    if (was_outside) {
        flow_control_on_enter(&canal->flow, pcb->ship.direction);
    }

    canal->has_running = 1;
    canal->running = pcb;

    pcb->thread.state = UL_THREAD_RUNNING;
    pcb->ship.state = STATE_RUNNING;

    os_logf(
        "CANAL: barco %d ejecutando (prio=%d vel=%d restante=%d quantum=%d)",
        pcb->ship.id,
        pcb->ship.priority,
        pcb->ship.speed,
        pcb->thread.remaining_time,
        pcb->thread.quantum
    );

    return 1;
}


int canal_step_ship(canal_t* canal, ship_thread_t* pcb) {
    if (canal == 0 || pcb == 0) return 0;
    if (pcb->canal_pos < 0) return 0;
    if (!canal_pos_in_range(canal, pcb->canal_pos)) return 0;

    int current_pos = pcb->canal_pos;
    int next = canal_next_pos(pcb, current_pos);

    // Salida: el siguiente paso sale del canal.
    if (!canal_pos_in_range(canal, next)) {

    #if defined(ARDUINO)
        canal_lock_cell(canal, current_pos);
    #endif

        canal->cells[current_pos] = -1;

    #if defined(ARDUINO)
        canal_unlock_cell(canal, current_pos);
    #endif

        pcb->canal_pos = -1;

        flow_control_on_exit(
            &canal->flow,
            pcb->ship.direction
        );

        return 2;
    }

    #if defined(ARDUINO)
        canal_lock_two_cells_ordered(canal, current_pos, next);
    #endif

        // Validación: debe estar en su celda actual.
        if (canal->cells[current_pos] != pcb->ship.id) {
    #if defined(ARDUINO)
            canal_unlock_two_cells_ordered(canal, current_pos, next);
    #endif
            return 0;
        }

    // Si la celda siguiente está ocupada, está bloqueado.
    if (canal->cells[next] != -1) {
    #if defined(ARDUINO)
            canal_unlock_two_cells_ordered(canal, current_pos, next);
    #endif
    return 0;
    }

    canal->cells[current_pos] = -1;
    canal->cells[next] = pcb->ship.id;
    pcb->canal_pos = next;

    #if defined(ARDUINO)
        canal_unlock_two_cells_ordered(canal, current_pos, next);
    #endif
    return 1;
}

int canal_avanzar_una_pos(canal_t* canal, ship_thread_t* pcb) {
    return canal_step_ship(canal, pcb);
}

// remover proceso actual (preemption)
ship_thread_t* canal_remove_current(canal_t* canal) {
    if (canal == 0) return 0;

    if (!canal->has_running || canal->running == 0) {
        return 0;
    }

    ship_thread_t* p = canal->running;

    os_logf(
        "CANAL: barco %d preemptado (restante=%d quantum=%d)",
        p->ship.id,
        p->thread.remaining_time,
        p->thread.quantum
    );

    p->thread.state = UL_THREAD_READY;
    p->ship.state = STATE_READY;

    canal->has_running = 0;
    canal->running = 0;

    return p;
}

ship_thread_t* canal_update(canal_t* canal) {
    if (canal == 0) return 0;

    if (!canal->has_running || canal->running == 0) {
        return 0;
    }

    ship_thread_t* p = canal->running;

    os_logf(
        "CANAL: barco %d ejecutando (restante=%d quantum=%d)",
        p->ship.id,
        p->thread.remaining_time,
        p->thread.quantum
    );

#if !defined(ARDUINO)
    if (p->thread.backend_handle == 0) {
        int steps = (p->ship.speed > 0) ? p->ship.speed : 1;

        for (int i = 0; i < steps; i++) {
            int r = canal_step_ship(canal, p);

            if (r == 1) {
                if (p->thread.remaining_time > 0) {
                    p->thread.remaining_time--;
                }
            } else if (r == 2) {
                p->thread.remaining_time = 0;
                break;
            } else {
                break;
            }
        }
    }
#endif

    if (p->thread.remaining_time <= 0) {
        os_logf("CANAL: barco %d sale", p->ship.id);

        p->thread.state = UL_THREAD_DONE;
        p->ship.state = STATE_DONE;

        canal->has_running = 0;
        canal->running = 0;

        return p;
    }

    return 0;
}

int canal_is_free(canal_t* canal) {
    if (canal == 0) return 1;
    return canal->has_running == 0;
}