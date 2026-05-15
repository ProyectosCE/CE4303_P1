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
 *
 * @details
 * Representación interna:
 * - `canal->cells[pos]` guarda el `ship.id` ocupando la celda física, o `-1`
 *   si está libre.
 * - `canal->active[]` mantiene punteros a los `ship_thread_t` que están dentro
 *   del canal (modelo lógico). `active_count` es la cantidad válida.
 * - `active_direction` es `FLOW_DIR_NONE` cuando el canal está vacío.
 *
 * Concurrencia (ESP32):
 * - Se usa un mutex por celda para proteger `cells[]` ante accesos concurrentes
 *   (múltiples tareas de barcos + app_loop).
 * - Para mover un barco de `current_pos` a `next`, se bloquean ambas celdas en
 *   orden creciente (evita deadlocks).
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

static void canal_remove_active_ptr(
    canal_t* canal,
    ship_thread_t* pcb
);

static int canal_position_used_by_active(
    const canal_t* canal,
    int pos,
    const ship_thread_t* self
);

static int canal_occupant_at(
    const canal_t* canal,
    int pos,
    const ship_thread_t* self
);

static void canal_validate_no_duplicate_positions(
    const canal_t* canal,
    const char* where
);


#if defined(ARDUINO)
static void canal_lock_cell(canal_t* canal, int pos);
static void canal_unlock_cell(canal_t* canal, int pos);
static void canal_lock_two_cells_ordered(canal_t* canal, int a, int b);
static void canal_unlock_two_cells_ordered(canal_t* canal, int a, int b);
#endif

/**
 * @brief Inicializa estructura del canal, flow y mutex por celda (ESP32).
 *
 * @param canal Instancia a inicializar.
 * @param length Longitud lógica (se acota a `CANAL_MAX_CELLS`).
 * @param flow_policy Política de admisión por dirección (equidad, letrero, tico).
 *
 * @attention **Creación de mutex por celda**
 * En `ARDUINO`, cada `cell_mutex[i]` se crea con `xSemaphoreCreateMutex()` una sola vez.
 */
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
    /*
     * ========================================================================
     *  MUTEX POR CELDA — creación en arranque (FreeRTOS)
     * ========================================================================
     * Un semáforo mutex por posición protege canal->cells[pos] ante accesos
     * concurrentes desde ship_task (vTask) y app_loop.
     */
    for (int i = 0; i < CANAL_MAX_CELLS; i++) {
        if (canal->cell_mutex[i] == 0) {
            canal->cell_mutex[i] = xSemaphoreCreateMutex();
        }
    }
#endif
}

#if defined(ARDUINO)

/**
 * @brief **[MUTEX CELDA]** Toma el lock de una celda (`xSemaphoreTake`, bloqueante).
 * @param pos Índice de celda [0, length).
 */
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

/**
 * @brief **[MUTEX CELDA]** Libera el lock de una celda (`xSemaphoreGive`).
 */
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

/**
 * @brief **[MUTEX — ORDEN ANTI-DEADLOCK]** Bloquea dos celdas en orden creciente de índice.
 *
 * @details
 * Siempre se toma primero `min(a,b)` y luego `max(a,b)`. Así dos tareas que mueven
 * barcos en sentidos opuestos no se bloquean mutuamente al cruzar celdas adyacentes.
 */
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

/**
 * @brief **[MUTEX]** Libera dos celdas en orden inverso al lock (second, then first).
 */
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

/**
 * @brief Verifica si un barco puede ser admitido en el canal en este momento.
 *
 * @details
 * Reglas principales:
 * - Respeta el límite `CANAL_MAX_ACTIVE`.
 * - Respeta la política de `flow_control` (solo dirección activa).
 * - Si ya hay barcos dentro, no se admite dirección contraria.
 * - La celda de entrada (o la celda guardada, si restore) debe estar libre.
 *
 * Esta función NO modifica el estado del canal; es una consulta.
 *
 * @return 1 si puede entrar/restaurar, 0 si no.
 */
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
        canal->active_direction != (int)pcb->ship.direction) {
        return 0;
    }

    /*
     * Si el barco ya está físicamente dentro del canal.
     */
    if (pcb->canal_pos >= 0) {
        return canal_active_contains(canal, pcb);
    }

    int target_pos = pcb->has_saved_position
    ? pcb->saved_canal_pos
    : canal_entry_pos(canal, pcb);

if (!canal_pos_in_range(canal, target_pos)) {
    return 0;
}

#if defined(ARDUINO)
    /* [MUTEX] Lectura atómica de celda de entrada/restauración. */
    canal_lock_cell(canal, target_pos);
#endif

int ocupado_por = canal_occupant_at(
    canal,
    target_pos,
    pcb
);

#if defined(ARDUINO)
    canal_unlock_cell(canal, target_pos);
#endif


return ocupado_por == -1;
}

/**
 * @brief Indica si un barco puede avanzar una celda (sin ejecutar el movimiento).
 *
 * @details
 * La condición base es:
 * - La celda actual debe contener el `ship.id` del barco.
 * - La celda siguiente debe estar libre.
 * - Si el siguiente paso sale del canal, se considera que puede “avanzar”
 *   (salida).
 *
 * Thread-safety:
 * - En ESP32 se bloquean ambas celdas (actual y siguiente) en orden para leer
 *   consistentemente.
 */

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

/**
 * @brief Devuelve el ID del barco que bloquea el siguiente avance.
 *
 * @return `-1` si no hay bloqueador (siguiente celda fuera del canal o libre),
 *         o `ship.id` del ocupante de la celda siguiente.
 */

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

/**
 * @brief Bloquea todas las celdas del canal (solo ESP32).
 *
 * @details
 * Utilizado para tomar snapshots consistentes (OLED/telemetría). En simulación
 * es no-op.
 */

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

/**
 * @brief Desbloquea todas las celdas del canal (solo ESP32).
 */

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




/** @brief Diagnóstico: detecta dos activos en la misma `canal_pos` (corrupción). */
static void canal_validate_no_duplicate_positions(
    const canal_t* canal,
    const char* where
) {
    if (canal == 0) return;

    for (int i = 0; i < canal->active_count; i++) {
        const ship_thread_t* a = canal->active[i];

        if (a == 0) continue;
        if (a->canal_pos < 0) continue;

        for (int j = i + 1; j < canal->active_count; j++) {
            const ship_thread_t* b = canal->active[j];

            if (b == 0) continue;
            if (b->canal_pos < 0) continue;

            if (a->canal_pos == b->canal_pos) {
                os_logf(
                    "CANAL_ERROR: duplicate_pos where=%s pos=%d barco_a=%d barco_b=%d",
                    (where != 0) ? where : "?",
                    a->canal_pos,
                    a->ship.id,
                    b->ship.id
                );
            }
        }
    }
}


static int canal_occupant_at(
    const canal_t* canal,
    int pos,
    const ship_thread_t* self
) {
    if (canal == 0) {
        return -1;
    }

    if (pos < 0 || pos >= canal->length) {
        return -1;
    }

    /*
     * Primero revisamos cells[].
     */
    if (canal->cells[pos] != -1) {
        return canal->cells[pos];
    }

    /*
     * Luego revisamos active[] por si hay desincronización
     * entre el array físico y la lista de activos.
     */
    for (int i = 0; i < canal->active_count; i++) {
        const ship_thread_t* p = canal->active[i];

        if (p == 0) continue;
        if (p == self) continue;

        if (p->canal_pos == pos) {
            return p->ship.id;
        }
    }

    return -1;
}


/**
 * @brief Intenta ingresar un barco al canal (nuevo o restauración).
 *
 * @details
 * Función de alto nivel usada por el dispatcher:
 * - Si el barco tiene contexto guardado (`has_saved_position`), intenta
 *   `canal_try_restore_ship()`.
 * - Si no, intenta `canal_try_enter_new()`.
 *
 * @return 1 si entró/restauró, 0 en caso contrario.
 */
int canal_try_enter(
    canal_t* canal,
    ship_thread_t* pcb
) {
    if (pcb == 0) return 0;

    if (pcb->has_saved_position) {
        return canal_try_restore_ship(
            canal,
            pcb,
            -1
        );
    }

    return canal_try_enter_new(
        canal,
        pcb,
        -1
    );
}



    /**
     * @brief Suspende (saca) un barco del canal, guardando su posición para restore.
     *
     * @details
     * Operación usada por preempción (PRIORITY/SRTN/EDF/RR):
     * - Libera la celda física.
     * - Marca `has_saved_position` y `saved_canal_pos`.
     * - Actualiza `active[]`, `active_count`, `active_direction` y flow_control.
     * - Resetea estados del hilo/barco a READY.
     *
     * @param now_ticks Tick actual (para logs).
     * @param reason Texto para diagnóstico (puede ser `NULL`).
     * @return 1 si suspendió, 0 si no se pudo (estado inconsistente).
     */




int canal_suspend_ship(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks,
    const char* reason
) {
    if (canal == 0 || pcb == 0) return 0;
    if (pcb->canal_pos < 0) return 0;

    int pos = pcb->canal_pos;

    if (!canal_pos_in_range(canal, pos)) {
        return 0;
    }

#if defined(ARDUINO)
    canal_lock_cell(canal, pos);
#endif

    if (canal->cells[pos] != pcb->ship.id) {
        int actual = canal->cells[pos];

#if defined(ARDUINO)
        canal_unlock_cell(canal, pos);
#endif

        os_logf(
            "CANAL_ERROR: suspend barco=%d pos=%d cell=%d",
            pcb->ship.id,
            pos,
            actual
        );

        return 0;
    }

    pcb->saved_canal_pos = pos;
    pcb->has_saved_position = 1;

    canal->cells[pos] = -1;

#if defined(ARDUINO)
    canal_unlock_cell(canal, pos);
#endif

    pcb->canal_pos = -1;

    pcb->exec_state = SHIP_EXEC_SUSPENDED;
    pcb->thread.state = UL_THREAD_READY;
    pcb->ship.state = STATE_READY;

    canal_remove_active_ptr(canal, pcb);

    if (canal->active_count == 0) {
        canal->active_direction = FLOW_DIR_NONE;
    } else if (canal->active[0] != 0) {
        canal->active_direction = canal->active[0]->ship.direction;
    }

    flow_control_on_suspend(
        &canal->flow,
        pcb->ship.direction
    );

    os_logf(
        "CTX_SAVE: tick=%d barco=%d pos=%d reason=%s activos=%d",
        now_ticks,
        pcb->ship.id,
        pcb->saved_canal_pos,
        (reason != 0) ? reason : "preempt",
        canal->active_count
    );

    return 1;
}

/**
 * @brief Restaura un barco suspendido a su posición guardada si está libre.
 *
 * @details
 * Validación fuerte: antes de escribir en `cells[]` se verifica que la posición
 * está libre tanto en `cells[]` como en `active[]` para tolerar estados
 * transitorios/bugs.
 *
 * Si la posición está ocupada, el barco pasa a estado `SHIP_EXEC_WAIT_RESTORE`
 * y permanece fuera del canal.
 */

int canal_try_restore_ship(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks
) {
    if (canal == 0 || pcb == 0) return 0;

    if (!pcb->has_saved_position) {
        return canal_try_enter_new(
            canal,
            pcb,
            now_ticks
        );
    }

    if (canal->active_count >= CANAL_MAX_ACTIVE) {
        return 0;
    }

    if (!flow_control_puede_entrar(&canal->flow, pcb->ship.direction)) {
        return 0;
    }

    if (canal->active_count > 0 &&
        canal->active_direction != (int)pcb->ship.direction) {
        return 0;
    }

    int pos = pcb->saved_canal_pos;

    if (!canal_pos_in_range(canal, pos)) {
        return 0;
    }

    /*
     * Validación fuerte:
     * Antes de restaurar, la posición debe estar libre tanto en cells[]
     * como en active[].
     */
    int ocupado_por = -1;

#if defined(ARDUINO)
    canal_lock_cell(canal, pos);
#endif

    if (canal->cells[pos] != -1) {
        ocupado_por = canal->cells[pos];
    }

    for (int i = 0; i < canal->active_count; i++) {
        ship_thread_t* other = canal->active[i];

        if (other == 0) continue;
        if (other == pcb) continue;

        if (other->canal_pos == pos) {
            ocupado_por = other->ship.id;
            break;
        }
    }

    if (ocupado_por != -1) {
#if defined(ARDUINO)
        canal_unlock_cell(canal, pos);
#endif

        pcb->exec_state = SHIP_EXEC_WAIT_RESTORE;

        os_logf(
            "WAIT_RESTORE: tick=%d barco=%d pos=%d ocupado_por=%d",
            now_ticks,
            pcb->ship.id,
            pos,
            ocupado_por
        );

        return 0;
    }

    canal->cells[pos] = pcb->ship.id;
    pcb->canal_pos = pos;

#if defined(ARDUINO)
    canal_unlock_cell(canal, pos);
#endif

    pcb->exec_state = SHIP_EXEC_RUNNING;
    pcb->thread.state = UL_THREAD_RUNNING;
    pcb->ship.state = STATE_RUNNING;

    if (!canal_active_contains(canal, pcb)) {
        canal->active[canal->active_count] = pcb;
        canal->active_count++;
    }

    /*
     * Verificación defensiva después de agregarlo.
     * Si esto llega a disparar, hay corrupción de active[].
     */
    for (int i = 0; i < canal->active_count; i++) {
        ship_thread_t* a = canal->active[i];

        if (a == 0) continue;
        if (a->canal_pos < 0) continue;

        for (int j = i + 1; j < canal->active_count; j++) {
            ship_thread_t* b = canal->active[j];

            if (b == 0) continue;
            if (b->canal_pos < 0) continue;

            if (a->canal_pos == b->canal_pos) {
                os_logf(
                    "CANAL_ERROR: duplicate_pos pos=%d barco_a=%d barco_b=%d",
                    a->canal_pos,
                    a->ship.id,
                    b->ship.id
                );

                return 0;
            }
        }
    }

    if (canal->active_direction == FLOW_DIR_NONE) {
        canal->active_direction = (int)pcb->ship.direction;
    }

    flow_control_on_restore(
        &canal->flow,
        pcb->ship.direction
    );

    canal_refresh_legacy_running(canal);

    os_logf(
        "CTX_RESTORE: tick=%d barco=%d pos=%d dir=%d activos=%d",
        now_ticks,
        pcb->ship.id,
        pcb->canal_pos,
        pcb->ship.direction,
        canal->active_count
    );

    return 1;
}

static void canal_remove_active_ptr(
    canal_t* canal,
    ship_thread_t* pcb
) {
    if (canal == 0 || pcb == 0) return;

    int write = 0;

    for (int read = 0; read < canal->active_count; read++) {
        if (canal->active[read] == pcb) {
            continue;
        }

        canal->active[write] = canal->active[read];
        write++;
    }

    for (int i = write; i < CANAL_MAX_ACTIVE; i++) {
        canal->active[i] = 0;
    }

    canal->active_count = write;
    canal_refresh_legacy_running(canal);
}


/**
 * @brief Admite un barco **nuevo** en la celda de entrada de su dirección.
 *
 * @details Bajo mutex de celda de entrada en ESP32; actualiza `active[]` y flow.
 * @return 1 si entró, 0 si celda ocupada o reglas de flow/capacidad fallan.
 */
int canal_try_enter_new(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks
) {
    if (canal == 0 || pcb == 0) return 0;

    if (canal->active_count >= CANAL_MAX_ACTIVE) {
        return 0;
    }

    if (!flow_control_puede_entrar(&canal->flow, pcb->ship.direction)) {
        return 0;
    }

    if (canal->active_count > 0 &&
        canal->active_direction != (int)pcb->ship.direction) {
        return 0;
    }

    int entry = canal_entry_pos(canal, pcb);

    if (!canal_pos_in_range(canal, entry)) {
        return 0;
    }

#if defined(ARDUINO)
    canal_lock_cell(canal, entry);
#endif

    int ocupado_por = canal_occupant_at(
        canal,
        entry,
        pcb
    );

    if (ocupado_por != -1) {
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

    pcb->saved_canal_pos = entry;
    pcb->has_saved_position = 1;

    pcb->exec_state = SHIP_EXEC_RUNNING;
    pcb->thread.state = UL_THREAD_RUNNING;
    pcb->ship.state = STATE_RUNNING;

    if (!canal_active_contains(canal, pcb)) {
        canal->active[canal->active_count] = pcb;
        canal->active_count++;
    }

    if (canal->active_direction == FLOW_DIR_NONE) {
        canal->active_direction = (int)pcb->ship.direction;
    }

    flow_control_on_enter(
        &canal->flow,
        pcb->ship.direction
    );

    canal_refresh_legacy_running(canal);

    os_logf(
        "CANAL_ENTER_NEW: tick=%d barco=%d pos=%d dir=%d prio=%d activos=%d",
        now_ticks,
        pcb->ship.id,
        pcb->canal_pos,
        pcb->ship.direction,
        pcb->ship.priority,
        canal->active_count
    );


    canal_validate_no_duplicate_positions(
    canal,
    "enter_new"
    );
    return 1;
}


static int canal_position_used_by_active(
    const canal_t* canal,
    int pos,
    const ship_thread_t* self
) {
    if (canal == 0) return -1;

    for (int i = 0; i < canal->active_count; i++) {
        const ship_thread_t* p = canal->active[i];

        if (p == 0) continue;
        if (p == self) continue;

        if (p->canal_pos == pos) {
            return p->ship.id;
        }
    }

    return -1;
}


/**
 * @brief Ejecuta un paso físico del barco dentro del canal (mover una celda).
 *
 * @details
 * Semántica de retorno:
 * - `0`: no se movió (bloqueado o inconsistencia)
 * - `1`: se movió a la siguiente celda
 * - `2`: salió del canal (cruzó la frontera)
 *
 * @attention En ESP32 usa `canal_lock_two_cells_ordered(current, next)` para el movimiento.
 */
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

    pcb->saved_canal_pos = next;
    pcb->has_saved_position = 1;

#if defined(ARDUINO)
    canal_unlock_two_cells_ordered(canal, current_pos, next);
#endif

    os_logf(
    "MOVE: barco=%d from=%d to=%d",
    pcb->ship.id,
    current_pos,
    next
    );

    return 1;
}

/**
 * @brief Alias/compatibilidad: avanza una posición.
 */

int canal_avanzar_una_pos(
    canal_t* canal,
    ship_thread_t* pcb
) {
    return canal_step_ship(canal, pcb);
}

/**
 * @brief Cantidad de barcos activos dentro del canal.
 */

int canal_active_count(
    const canal_t* canal
) {
    if (canal == 0) return 0;
    return canal->active_count;
}

/**
 * @brief Dirección activa del canal.
 *
 * @return `FLOW_DIR_NONE` si el canal está vacío.
 */

int canal_get_active_direction(
    const canal_t* canal
) {
    if (canal == 0) return FLOW_DIR_NONE;

    // Por diseño, active_direction es FLOW_DIR_NONE cuando el canal está vacío.
    // Reforzamos eso por seguridad ante estados transitorios.
    if (canal->active_count <= 0) return FLOW_DIR_NONE;

    return canal->active_direction;
}

/**
 * @brief Obtiene el i-ésimo barco activo.
 */

ship_thread_t* canal_active_at(
    const canal_t* canal,
    int index
) {
    if (canal == 0) return 0;
    if (index < 0 || index >= canal->active_count) return 0;

    return canal->active[index];
}

/**
 * @brief Ordena `active[]` desde “adelante” hacia “atrás” según la dirección.
 *
 * @details
 * Este orden se usa para renderizado (OLED) y para políticas que necesitan
 * conocer al barco “más adelantado”.
 */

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

/**
 * @brief Extrae barcos terminados (DONE) de la lista activa.
 *
 * @param finished Buffer opcional para devolver punteros a terminados.
 * @param max_finished Capacidad del buffer `finished`.
 * @return Cantidad de barcos detectados como finalizados.
 */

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

/**
 * @brief Indica si el canal está libre (sin activos).
 */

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

