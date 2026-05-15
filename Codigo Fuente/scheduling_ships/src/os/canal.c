#include "os/canal.h"
#include "os/os_log.h"

#include <ul_thread.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

/**
 * @file canal.c
 * @brief Implementación del canal físico y control de entrada/salida.
 */

static int canal_pos_in_range(
    const canal_t* canal,
    int pos
);

static int canal_entry_pos(
    const canal_t* canal,
    const ship_thread_t* pcb
);

static int canal_next_pos(
    const ship_thread_t* pcb,
    int pos
);

static int canal_place_if_needed(
    canal_t* canal,
    ship_thread_t* pcb
);

static int canal_active_contains(
    const canal_t* canal,
    const ship_thread_t* pcb
);

static void canal_refresh_legacy_running(
    canal_t* canal
);

#if defined(ARDUINO)
static void canal_lock_cell(canal_t* canal, int pos);
static void canal_unlock_cell(canal_t* canal, int pos);
static void canal_lock_two_cells_ordered(canal_t* canal, int a, int b);
static void canal_unlock_two_cells_ordered(canal_t* canal, int a, int b);
#endif

void canal_init(
    canal_t* canal,
    int length,
    flow_policy_t flow_policy
) {
    if (canal == 0) return;

    canal->length = length;

    if (canal->length <= 0) {
        canal->length = 1;
    }

    if (canal->length > CANAL_MAX_CELLS) {
        canal->length = CANAL_MAX_CELLS;
    }

    canal->active_count = 0;
    canal->active_direction = FLOW_DIR_NONE;

    canal->has_running = 0;
    canal->running = 0;

    for (int i = 0; i < CANAL_MAX_ACTIVE; i++) {
        canal->active[i] = 0;
    }

    flow_control_init(
        &canal->flow,
        flow_policy
    );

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
static void canal_lock_cell(
    canal_t* canal,
    int pos
) {
    if (canal == 0) return;

    if (pos < 0 ||
        pos >= (int)(sizeof(canal->cell_mutex) / sizeof(canal->cell_mutex[0]))) {
        return;
    }

    if (canal->cell_mutex[pos] != 0) {
        xSemaphoreTake(canal->cell_mutex[pos], portMAX_DELAY);
    }
}

static void canal_unlock_cell(
    canal_t* canal,
    int pos
) {
    if (canal == 0) return;

    if (pos < 0 ||
        pos >= (int)(sizeof(canal->cell_mutex) / sizeof(canal->cell_mutex[0]))) {
        return;
    }

    if (canal->cell_mutex[pos] != 0) {
        xSemaphoreGive(canal->cell_mutex[pos]);
    }
}

static void canal_lock_two_cells_ordered(
    canal_t* canal,
    int a,
    int b
) {
    if (a == b) {
        canal_lock_cell(canal, a);
        return;
    }

    int first = (a < b) ? a : b;
    int second = (a < b) ? b : a;

    canal_lock_cell(canal, first);
    canal_lock_cell(canal, second);
}

static void canal_unlock_two_cells_ordered(
    canal_t* canal,
    int a,
    int b
) {
    if (a == b) {
        canal_unlock_cell(canal, a);
        return;
    }

    int first = (a < b) ? a : b;
    int second = (a < b) ? b : a;

    canal_unlock_cell(canal, second);
    canal_unlock_cell(canal, first);
}
#endif

static int canal_pos_in_range(
    const canal_t* canal,
    int pos
) {
    return canal != 0 &&
           pos >= 0 &&
           pos < canal->length;
}

static int canal_entry_pos(
    const canal_t* canal,
    const ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return 0;

    if (pcb->ship.direction == DIR_LEFT_TO_RIGHT) {
        return 0;
    }

    return canal->length - 1;
}

static int canal_next_pos(
    const ship_thread_t* pcb,
    int pos
) {
    if (pcb == 0) return pos;

    if (pcb->ship.direction == DIR_LEFT_TO_RIGHT) {
        return pos + 1;
    }

    return pos - 1;
}

static int canal_active_contains(
    const canal_t* canal,
    const ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return 0;

    for (int i = 0; i < canal->active_count; i++) {
        if (canal->active[i] == pcb) {
            return 1;
        }
    }

    return 0;
}

static void canal_refresh_legacy_running(
    canal_t* canal
) {
    if (canal == 0) return;

    canal->has_running = canal->active_count > 0;
    canal->running = (canal->active_count > 0)
        ? canal->active[0]
        : 0;

    if (canal->active_count == 0) {
        canal->active_direction = FLOW_DIR_NONE;
    }
}

int canal_can_accept(
    canal_t* canal,
    ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return 0;

    if (canal->active_count >= CANAL_MAX_ACTIVE) {
        return 0;
    }

    /*
     * flow_control decide si esa dirección puede entrar.
     * Importante: app debe llamar antes a ship_scheduler_select_direction().
     */
    if (!flow_control_puede_entrar(&canal->flow, pcb->ship.direction)) {
        return 0;
    }

    /*
     * Si ya hay barcos dentro, solo se acepta la misma dirección.
     */
    if (canal->active_count > 0 &&
        canal->active_direction != pcb->ship.direction) {
        return 0;
    }

    /*
     * Si el barco ya está físicamente dentro del canal.
     */
    if (pcb->canal_pos >= 0) {
        return canal_active_contains(canal, pcb);
    }

    int entry = canal_entry_pos(canal, pcb);

    if (!canal_pos_in_range(canal, entry)) {
        return 0;
    }

#if defined(ARDUINO)
    canal_lock_cell(canal, entry);
#endif

    int can_enter = canal->cells[entry] == -1;

#if defined(ARDUINO)
    canal_unlock_cell(canal, entry);
#endif

    return can_enter;
}

int canal_can_advance(
    canal_t* canal,
    const ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return 0;
    if (pcb->canal_pos < 0) return 0;
    if (!canal_pos_in_range(canal, pcb->canal_pos)) return 0;

    int current_pos = pcb->canal_pos;
    int next = canal_next_pos(pcb, current_pos);

    /*
     * Si el siguiente paso sale del canal, puede avanzar.
     */
    if (!canal_pos_in_range(canal, next)) {
        return 1;
    }

#if defined(ARDUINO)
    canal_lock_two_cells_ordered(canal, current_pos, next);
#endif

    int can = 0;

    if (canal->cells[current_pos] == pcb->ship.id &&
        canal->cells[next] == -1) {
        can = 1;
    }

#if defined(ARDUINO)
    canal_unlock_two_cells_ordered(canal, current_pos, next);
#endif

    return can;
}

int canal_blocker_id(
    canal_t* canal,
    const ship_thread_t* pcb
) {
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

    if (canal->cells[current_pos] == pcb->ship.id &&
        canal->cells[next] != -1) {
        id = canal->cells[next];
    }

#if defined(ARDUINO)
    canal_unlock_two_cells_ordered(canal, current_pos, next);
#endif

    return id;
}

void canal_lock_all_cells(
    canal_t* canal
) {
    if (canal == 0) return;

#if defined(ARDUINO)
    for (int i = 0; i < canal->length; i++) {
        canal_lock_cell(canal, i);
    }
#else
    (void)canal;
#endif
}

void canal_unlock_all_cells(
    canal_t* canal
) {
    if (canal == 0) return;

#if defined(ARDUINO)
    for (int i = canal->length - 1; i >= 0; i--) {
        canal_unlock_cell(canal, i);
    }
#else
    (void)canal;
#endif
}

static int canal_place_if_needed(
    canal_t* canal,
    ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return 0;

    if (pcb->canal_pos >= 0) {
        if (canal_pos_in_range(canal, pcb->canal_pos) &&
            canal->cells[pcb->canal_pos] == pcb->ship.id) {
            return 1;
        }

        return 0;
    }

    int entry = canal_entry_pos(canal, pcb);

    if (!canal_pos_in_range(canal, entry)) {
        return 0;
    }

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

int canal_try_enter(
    canal_t* canal,
    ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return 0;

    /*
     * Ya NO se revisa canal->has_running.
     * El canal puede tener más de un barco en el mismo sentido.
     */
    if (!canal_can_accept(canal, pcb)) {
        return 0;
    }

    int was_outside = pcb->canal_pos < 0;

    if (!canal_place_if_needed(canal, pcb)) {
        return 0;
    }

    if (!canal_active_contains(canal, pcb)) {
        if (canal->active_count >= CANAL_MAX_ACTIVE) {
            return 0;
        }

        canal->active[canal->active_count] = pcb;
        canal->active_count++;
    }

    if (canal->active_direction == FLOW_DIR_NONE) {
        canal->active_direction = pcb->ship.direction;
    }

    if (was_outside) {
        flow_control_on_enter(
            &canal->flow,
            pcb->ship.direction
        );
    }

    pcb->thread.state = UL_THREAD_RUNNING;
    pcb->ship.state = STATE_RUNNING;

    canal_refresh_legacy_running(canal);

    os_logf(
        "CANAL: barco %d entra (dir=%d prio=%d vel=%d activos=%d)",
        pcb->ship.id,
        pcb->ship.direction,
        pcb->ship.priority,
        pcb->ship.speed,
        canal->active_count
    );

    return 1;
}

int canal_step_ship(
    canal_t* canal,
    ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return 0;
    if (pcb->canal_pos < 0) return 0;
    if (!canal_pos_in_range(canal, pcb->canal_pos)) return 0;

    int current_pos = pcb->canal_pos;
    int next = canal_next_pos(pcb, current_pos);

    /*
     * Salida: el siguiente paso sale del canal.
     */
    if (!canal_pos_in_range(canal, next)) {
#if defined(ARDUINO)
        canal_lock_cell(canal, current_pos);
#endif

        if (canal->cells[current_pos] == pcb->ship.id) {
            canal->cells[current_pos] = -1;
        }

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

    if (canal->cells[current_pos] != pcb->ship.id) {
#if defined(ARDUINO)
        canal_unlock_two_cells_ordered(canal, current_pos, next);
#endif
        return 0;
    }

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

int canal_avanzar_una_pos(
    canal_t* canal,
    ship_thread_t* pcb
) {
    return canal_step_ship(canal, pcb);
}

int canal_active_count(
    const canal_t* canal
) {
    if (canal == 0) return 0;
    return canal->active_count;
}

int canal_get_active_direction(
    const canal_t* canal
) {
    if (canal == 0) return FLOW_DIR_NONE;

    // Por diseño, active_direction es FLOW_DIR_NONE cuando el canal está vacío.
    // Reforzamos eso por seguridad ante estados transitorios.
    if (canal->active_count <= 0) return FLOW_DIR_NONE;

    return canal->active_direction;
}

ship_thread_t* canal_active_at(
    const canal_t* canal,
    int index
) {
    if (canal == 0) return 0;
    if (index < 0 || index >= canal->active_count) return 0;

    return canal->active[index];
}

void canal_sort_active_front_to_back(
    canal_t* canal
) {
    if (canal == 0) return;

    for (int i = 0; i < canal->active_count - 1; i++) {
        for (int j = i + 1; j < canal->active_count; j++) {
            ship_thread_t* a = canal->active[i];
            ship_thread_t* b = canal->active[j];

            if (a == 0 || b == 0) continue;

            int swap = 0;

            if (canal->active_direction == DIR_LEFT_TO_RIGHT) {
                /*
                 * En izquierda -> derecha, va adelante el de mayor posición.
                 */
                swap = a->canal_pos < b->canal_pos;
            } else if (canal->active_direction == DIR_RIGHT_TO_LEFT) {
                /*
                 * En derecha -> izquierda, va adelante el de menor posición.
                 */
                swap = a->canal_pos > b->canal_pos;
            }

            if (swap) {
                canal->active[i] = b;
                canal->active[j] = a;
            }
        }
    }

    canal_refresh_legacy_running(canal);
}

int canal_collect_finished(
    canal_t* canal,
    ship_thread_t** finished,
    int max_finished
) {
    if (canal == 0) return 0;

    int finished_count = 0;
    int write = 0;

    for (int read = 0; read < canal->active_count; read++) {
        ship_thread_t* pcb = canal->active[read];

        if (pcb == 0) {
            continue;
        }

        if (pcb->thread.remaining_time <= 0 ||
            pcb->thread.state == UL_THREAD_DONE ||
            pcb->ship.state == STATE_DONE) {

            pcb->thread.state = UL_THREAD_DONE;
            pcb->ship.state = STATE_DONE;

            if (finished != 0 && finished_count < max_finished) {
                finished[finished_count] = pcb;
            }

            finished_count++;
            continue;
        }

        canal->active[write] = pcb;
        write++;
    }

    canal->active_count = write;

    for (int i = write; i < CANAL_MAX_ACTIVE; i++) {
        canal->active[i] = 0;
    }

    canal_refresh_legacy_running(canal);

    return finished_count;
}

int canal_is_free(
    canal_t* canal
) {
    if (canal == 0) return 1;
    return canal->active_count == 0;
}

/*
 * Función legacy.
 * En el nuevo modelo no debe usarse para controlar el flujo principal.
 */
ship_thread_t* canal_remove_current(
    canal_t* canal
) {
    if (canal == 0) return 0;
    if (canal->running == 0) return 0;

    ship_thread_t* p = canal->running;

    os_logf(
        "CANAL: canal_remove_current legacy para barco %d",
        p->ship.id
    );

    canal->running = 0;
    canal->has_running = 0;

    return p;
}

/*
 * Función legacy.
 * Se mantiene para compatibilidad mientras app.c se termina de migrar.
 * El nuevo flujo debe usar canal_collect_finished().
 */
ship_thread_t* canal_update(
    canal_t* canal
) {
    if (canal == 0) return 0;

    if (canal->active_count <= 0) {
        canal_refresh_legacy_running(canal);
        return 0;
    }

    canal_refresh_legacy_running(canal);

    ship_thread_t* p = canal->running;

    if (p == 0) {
        return 0;
    }

    if (p->thread.remaining_time <= 0) {
        p->thread.state = UL_THREAD_DONE;
        p->ship.state = STATE_DONE;

        ship_thread_t* finished[1];
        int n = canal_collect_finished(
            canal,
            finished,
            1
        );

        if (n > 0) {
            return finished[0];
        }
    }

    return 0;
}