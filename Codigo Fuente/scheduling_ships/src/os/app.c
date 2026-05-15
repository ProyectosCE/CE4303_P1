#include "os/app.h"
#include "os/canal.h"
#include "os/app_config.h"
#include "os/os_log.h"
#include "os/os_sync.h"
#include "../platform/interface.h"

/* Runtime ULT: creación de hilos, sleep/wake, wait_step_done. */
#include <ul_thread_backend.h>

/* Scheduler de colas, despacho al canal, PCB y políticas de flujo del canal. */
#include "os/ship_dispatcher.h"
#include "os/ship_scheduler.h"
#include "os/ship_thread.h"
#include "os/flow_control.h"

/* Salida visual: snapshots de colas (LED) y canal (OLED). */
#include "io/leds_cola.h"
#include "io/oled_canal.h"

#include <stdio.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

/**
 * @file app.c
 * @brief Núcleo de orquestación: ticks, calendarización, canal, hilos y sincronización.
 *
 * @details
 * Este archivo es la **capa de integración** del simulador. No redefine las políticas
 * en abstracto (eso vive en `ship_scheduler.c`), pero **aplica** preempción preemptiva
 * en el canal para PRIORITY, SRTN, EDF y RR, coordina admisión con `flow_control` y
 * protege invariantes compartidos con mutex global y mutex por celda del canal.
 *
 * @section app_arquitectura Arquitectura por capas
 * - **Configuración**: `app_config_get_effective()` → `build_from_config()`.
 * - **Colas / política CPU**: `ship_scheduler_*` (FIFO, PRIO, SJF, SRTN, EDF, RR).
 * - **Recurso canal**: `canal_*` + `flow_control_*` (dirección, celdas, `CANAL_MAX_ACTIVE`).
 * - **Despacho**: `ship_dispatcher_dispatch_to_canal()` (READY → RUNNING en canal).
 * - **Ejecución concurrente**: una vTask/pthread por barco (`create_ship_task` + `ship_task`).
 * - **I/O**: OLED/LEDs vía snapshots bajo sección crítica.
 *
 * @section app_tick Ciclo lógico de un tick (`app_loop`)
 * 1. **Fase crítica** (`os_sync_lock`): arribos, preempción canal, admisión.
 * 2. **Fase de ejecución** (sin lock global): `app_step_active_ships` — wake + wait ACK.
 * 3. **Fase crítica**: misses EDF, cleanup, segunda admisión (no RR), salida I/O.
 * 4. Espera temporal `tick_delay_ms` y `tick++`.
 *
 * @section app_sync Protección de recursos (defensa ante concurrencia)
 * | Recurso              | Mecanismo                          | Dónde en este archivo        |
 * |----------------------|------------------------------------|------------------------------|
 * | PCB, colas, admisión | `os_sync_lock` / `os_sync_unlock`  | `app_loop`, `app_update_outputs`, snapshots |
 * | `canal.cells[]`      | `canal_lock_cell` / dos celdas     | Indirecto vía `canal_*` en `ship_task` |
 * | Snapshot OLED        | `os_sync` + `canal_lock_all_cells` | `app_update_outputs`         |
 * | Intrusión sensor     | `volatile` + `__atomic_*`          | `app_on_ultrasonic_*` (ESP32)|
 *
 * @section app_sched Calendarización implementada aquí vs en scheduler
 * - **En scheduler**: orden en cola, EDF admisión U≤1, peek/dequeue, quantum RR en PCB.
 * - **En app.c**: preempción **dentro del canal** (expulsar activo para hacer sitio),
 *   RR al agotar quantum tras un paso, reglas **patrulla RTO**, admisión multi-barco
 *   con `app_admit_ships_to_canal()`.
 *
 * @see ship_scheduler.h Políticas y API de colas.
 * @see canal.h Mutex por celda en ESP32.
 * @see os_sync.h Mutex global del OS.
 */

/** @brief Instancia única del canal físico-lógico del experimento. */
static canal_t canal;

/** @brief Tabla de PCBs: un elemento por barco configurado (máx. `APP_MAX_TOTAL_SHIPS`). */
static ship_thread_t ship_threads[APP_MAX_TOTAL_SHIPS];

/**
 * @brief Marca si el barco i ya fue sometido al scheduler (arrival procesado).
 * @details Evita doble `ship_scheduler_submit` si `process_arrivals` se repite.
 */
static unsigned char submitted[APP_MAX_TOTAL_SHIPS];

/** @brief Cantidad válida de entradas en `ship_threads[]` tras `build_from_config`. */
static int ship_thread_count = 0;

/** @brief Reloj lógico discreto de la simulación (incrementa al final de `app_loop`). */
static int tick = 0;

/** @brief Duración real/aparente de un tick en milisegundos (desde config). */
static int tick_delay_ms = 1000;

/** @brief Contador auxiliar de barcos finalizados (telemetría). */
static int finished_ship_count = 0;

/**
 * @brief Bandera RR: hubo preempción por quantum en el tick actual.
 * @details Evita re-despachar en la misma iteración cuando RR expulsa al activo.
 */
static int rr_preempted_this_tick = 0;

/**
 * @brief Bandera RR: ya se admitió un barco al canal en este tick.
 * @details RR admite como máximo **un** nuevo despacho por tick (`app_admit_ships_to_canal`).
 */
static int rr_dispatched_this_tick = 0;

#if defined(ARDUINO)
/**
 * @brief Estado de intrusión ultrasónica (escrito desde tarea de plataforma, leído en `app_loop`).
 * @note Acceso con `__atomic_load_n` / `__atomic_store_n` para evitar data races.
 */
static volatile int g_intrusion_active = 0;

/**
 * @brief Pendiente de evacuar canal una vez por activación de intrusión.
 */
static volatile int g_intrusion_evac_pending = 0;

extern void platform_ultrasonic_start(void);

static void app_handle_intrusion_pause(void);
static void app_evict_canal_and_requeue_all(void);
#endif

static void app_update_outputs(void);
static void create_ship_task(ship_thread_t* pcb);
static void cleanup_finished_ship_task(ship_thread_t* pcb);
static void app_wait_or_yield(int ms);

/** @name Helpers_patrulla Reglas RTO / tiempo real (prioridad 3) */
/** @{ */
static int app_is_patrol(const ship_thread_t* pcb);
static int app_opposite_direction(int dir);
static int app_active_patrol_direction(void);
/** @} */

/** @name Helpers_preemption Selección de víctima en el canal */
/** @{ */
static ship_thread_t* app_worst_active_by_priority(void);
static ship_thread_t* app_worst_active_by_srtn(void);
static ship_thread_t* app_worst_active_by_edf(void);
static void app_after_successful_step(ship_thread_t* pcb);
/** @} */

/** @name Calendarizacion_preemption Preempción preemptiva en el canal */
/** @{ */
static int app_apply_priority_preemption(void);
static int app_priority_preempt_once(void);
static int app_apply_srtn_preemption(void);
static int app_srtn_preempt_once(void);
static int app_apply_edf_preemption(void);
static int app_edf_preempt_once(void);
/** @} */

static int app_dispatch_target_pos(const ship_thread_t* pcb);
static ship_thread_t* app_active_at_position(int pos);

/** @name Admision_y_ejecucion Canal + hilos */
/** @{ */
static int app_admit_ships_to_canal(void);
static int app_snapshot_active_ships(ship_thread_t** out, int max_out);
static void app_step_active_ships(void);
static void app_cleanup_finished_ships(void);
/** @} */

#if defined(ARDUINO)
/**
 * @brief Callback de plataforma: cambio de estado del sensor ultrasónico.
 *
 * @details
 * Se invoca desde una tarea/ISR de plataforma, **no** desde `app_loop`.
 * Por eso el estado se publica con atomics relajados: `app_loop` solo necesita
 * visibilidad eventual para pausar la simulación sin tomar `os_sync_lock` desde ISR.
 *
 * @param active 1 = intrusión detectada (dispara evacuación pendiente); 0 = liberada.
 */
void app_on_ultrasonic_intrusion_changed(int active) {
    if (active) {
        __atomic_store_n(&g_intrusion_active, 1, __ATOMIC_RELAXED);
        __atomic_store_n(&g_intrusion_evac_pending, 1, __ATOMIC_RELAXED);
        os_log("SENSOR: intrusión detectada (ON)");
    } else {
        __atomic_store_n(&g_intrusion_active, 0, __ATOMIC_RELAXED);
        os_log("SENSOR: intrusión liberada (OFF)");
        // Do not clear evac_pending here; if it was pending, it will be handled
        // and then cleared. This avoids edge races.
    }
}
#endif

/**
 * @brief Convierte `sched_policy_t` a cadena legible para logs de arranque.
 * @param policy Enumeración de política activa.
 * @return Nombre en mayúsculas o `"DESCONOCIDO"`.
 */
static const char* sched_policy_to_str(sched_policy_t policy) {
    switch (policy) {
        case SHIP_SCHED_FIFO:
            return "FIFO";
        case SHIP_SCHED_PRIORITY:
            return "PRIORITY";
        case SHIP_SCHED_SJF:
            return "SJF";
        case SHIP_SCHED_SRTN:
            return "SRTN";
        case SHIP_SCHED_EDF:
            return "EDF";
        case SHIP_SCHED_RR:
            return "RR";
        default:
            return "DESCONOCIDO";
    }
}


/**
 * @brief Estima duración total del trabajo en ticks (SJF / métricas).
 *
 * @details
 * Prioridad de fuentes: `thread.wcet_ticks` si está definido; si no,
 * \(\lceil \text{remaining\_time} / \text{speed} \rceil\) con mínimos en 1.
 *
 * @param pcb PCB del barco.
 * @return Ticks estimados de trabajo total; 0 si `pcb == NULL`.
 */
static int app_estimated_total_ticks(
    const ship_thread_t* pcb
) {
    if (pcb == 0) return 0;

    if (pcb->thread.wcet_ticks > 0) {
        return pcb->thread.wcet_ticks;
    }

    int speed = pcb->ship.speed;
    int distance = pcb->ship.remaining_time;

    if (speed <= 0) speed = 1;
    if (distance <= 0) distance = 1;

    return (distance + speed - 1) / speed;
}

/**
 * @brief Estima tiempo restante en ticks (SRTN / preempción en `app.c`).
 *
 * @details
 * Usa `thread.remaining_time` (distancia lógica restante en el canal) dividido
 * por `ship.speed`. Es la métrica que compara `app_srtn_preempt_once` entre
 * candidato en cola y víctima dentro del canal.
 *
 * @param pcb PCB del barco.
 * @return Ticks restantes estimados; 0 si no queda trabajo o `pcb == NULL`.
 */
static int app_estimated_remaining_ticks(
    const ship_thread_t* pcb
) {
    if (pcb == 0) return 0;

    int distance = pcb->thread.remaining_time;
    int speed = pcb->ship.speed;

    if (distance <= 0) return 0;
    if (speed <= 0) speed = 1;

    return (distance + speed - 1) / speed;
}


/**
 * @brief **[CALENDARIZACIÓN — RR]** Gestión de quantum tras un movimiento exitoso en el canal.
 *
 * @details
 * Invocada solo cuando `pcb->last_move_result == 1` desde `app_step_active_ships`.
 * Implementa la semántica **aproximativa** de Round-Robin en este simulador:
 * cada paso físico consumido dentro del canal decrementa `thread.quantum`.
 * Al llegar a 0, el barco es **suspendido** (`canal_suspend_ship`) y re-encolado.
 *
 * @par Invariantes de protección
 * - Se ejecuta en el contexto de `app_loop` (hilo principal), no dentro de `ship_task`.
 * - La suspensión libera la celda bajo mutex de canal (ver `canal_suspend_ship`).
 * - Las **patrullas** no participan en RR: su disciplina es RTO/EDF.
 *
 * @param pcb Barco que acaba de avanzar una celda con éxito.
 *
 * @note La política debe ser `SHIP_SCHED_RR`; en otras políticas retorna de inmediato.
 */
static void app_after_successful_step(
    ship_thread_t* pcb
) {
    if (pcb == 0) return;

    if (ship_scheduler_get_policy() != SHIP_SCHED_RR) {
        return;
    }

    if (app_is_patrol(pcb)) {
        /*
         * Patrullas: no se preemptan por RR.
         * Se manejan como EDF/RTO.
         */
        return;
    }

    if (pcb->thread.quantum > 0) {
        pcb->thread.quantum--;
    }

    if (pcb->thread.quantum <= 0 &&
        pcb->thread.remaining_time > 0) {

        os_logf(
            "PREEMPT: tick=%d barco=%d reason=RR_QUANTUM",
            tick,
            pcb->ship.id
        );

        if (canal_suspend_ship(&canal, pcb, tick, "RR_QUANTUM")) {
             rr_preempted_this_tick = 1;
            ship_scheduler_add(pcb);
        }
    }
}




/**
 * @brief Calcula la celda que el barco intentará ocupar al entrar o restaurarse.
 *
 * @details
 * - Con contexto guardado (`has_saved_position`): `saved_canal_pos`.
 * - Entrada nueva IZQ→DER: celda 0.
 * - Entrada nueva DER→IZQ: celda `canal.length - 1`.
 *
 * Usado por las rutinas de preempción para saber qué activo puede bloquear al candidato.
 *
 * @param pcb Candidato en cola o a despachar.
 * @return Índice de celda, o `-1` si parámetros inválidos.
 */
static int app_dispatch_target_pos(
    const ship_thread_t* pcb
) {
    if (pcb == 0) return -1;

    if (pcb->has_saved_position) {
        return pcb->saved_canal_pos;
    }

    if (pcb->ship.direction == DIR_LEFT_TO_RIGHT) {
        return 0;
    }

    if (pcb->ship.direction == DIR_RIGHT_TO_LEFT) {
        return canal.length - 1;
    }

    return -1;
}

/**
 * @brief Busca un barco activo que ocupe la celda `pos` en el canal.
 *
 * @details Recorre `canal.active[]` (lista lógica). Debe llamarse solo cuando
 * el llamador ya tiene coherencia de lectura (p. ej. bajo `os_sync_lock` en `app_loop`).
 *
 * @param pos Índice de celda en `[0, canal.length)`.
 * @return PCB del ocupante, o `NULL` si la celda está libre respecto a activos.
 */
static ship_thread_t* app_active_at_position(
    int pos
) {
    int n = canal_active_count(&canal);

    for (int i = 0; i < n; i++) {
        ship_thread_t* p = canal_active_at(&canal, i);

        if (p == 0) continue;

        if (p->canal_pos == pos) {
            return p;
        }
    }

    return 0;
}


/**
 * @brief **[SRTN]** Selecciona el activo con **mayor** tiempo restante estimado (víctima).
 *
 * @details
 * En SRTN preemptivo, al llenar el canal se expulsa el trabajo “más largo” entre
 * los que ya están dentro, si el candidato en cola es más corto.
 * Las patrullas se excluyen: no son víctimas de SRTN “normal”.
 *
 * @return PCB del peor activo, o `NULL` si no hay candidatos válidos.
 */
static ship_thread_t* app_worst_active_by_srtn(void) {
    ship_thread_t* worst = 0;
    int worst_ticks = -1;

    int n = canal_active_count(&canal);

    for (int i = 0; i < n; i++) {
        ship_thread_t* p = canal_active_at(&canal, i);

        if (p == 0) continue;

        /*
         * Las patrullas no se expulsan por SRTN normal.
         */
        if (app_is_patrol(p)) {
            continue;
        }

        int t = app_estimated_remaining_ticks(p);

        if (worst == 0 || t > worst_ticks) {
            worst = p;
            worst_ticks = t;
        }
    }

    return worst;
}


/**
 * @brief **[CALENDARIZACIÓN — SRTN]** Una iteración de preempción por tiempo restante menor.
 *
 * @details
 * Modelo de decisión (defensa académica):
 * 1. Solo actúa si la política global es `SHIP_SCHED_SRTN`.
 * 2. Cede el paso a patrullas RTO (activas o en cola).
 * 3. Obtiene `candidate` = mejor de la cola en la dirección que `flow_control` permite
 *    (copia de `flow` para no alterar equidad/letrero durante el peek).
 * 4. Si `canal_can_accept(candidate)` → **no preempta** (entrará por admisión normal).
 * 5. Respeta dirección homogénea del canal (no mezcla sentidos).
 * 6. **Caso POS**: candidato necesita celda `target_pos` ocupada por `blocker` con
 *    más tiempo restante → suspende `blocker` (`SRTN_POS`).
 * 7. **Caso CAPACITY**: canal lleno → suspende el activo de mayor tiempo restante si
 *    el candidato es estrictamente mejor (`SRTN_CAPACITY`).
 *
 * @par Protección de recursos
 * Debe ejecutarse bajo `os_sync_lock` en `app_loop` para que `active[]` y colas
 * no cambien entre peek y `canal_suspend_ship`.
 *
 * @return 1 si expulsó un activo y lo re-encoló; 0 si no hubo preempción.
 */
static int app_srtn_preempt_once(void) {
    if (ship_scheduler_get_policy() != SHIP_SCHED_SRTN) {
        return 0;
    }

    /*
     * Las patrullas tienen su regla RTO propia.
     * No mezclamos SRTN normal con patrullas.
     */
    if (app_active_patrol_direction() != FLOW_DIR_NONE ||
        ship_scheduler_has_patrol_waiting()) {
        return 0;
    }

    /*
     * Consultamos dirección usando una copia para no mutar flow real.
     */
    flow_control_t flow_copy = canal.flow;

    int dir = ship_scheduler_select_direction(
        &flow_copy,
        tick
    );

    if (dir == FLOW_DIR_NONE) {
        return 0;
    }

    ship_thread_t* candidate =
        ship_scheduler_peek_next_in_direction(dir);

    if (candidate == 0) {
        return 0;
    }

    if (app_is_patrol(candidate)) {
        return 0;
    }

    /*
     * Si ya puede entrar/restaurarse sin expulsar a nadie,
     * no hacemos preempción. app_admit_ships_to_canal() lo meterá.
     */
    if (canal_can_accept(&canal, candidate)) {
        return 0;
    }

    /*
     * No rompemos dirección activa del canal.
     */
    if (canal_active_count(&canal) > 0 &&
        canal.active_direction != FLOW_DIR_NONE &&
        canal.active_direction != (int)candidate->ship.direction) {
        return 0;
    }

    int candidate_ticks = app_estimated_remaining_ticks(candidate);

    if (candidate_ticks <= 0) {
        return 0;
    }

    ship_thread_t* victim = 0;
    const char* reason = 0;

    /*
     * Caso 1:
     * El candidato quiere entrar/restaurar en una posición ocupada.
     * Si el ocupante tiene mayor remaining_estimated_ticks, se suspende.
     */
    int target_pos = app_dispatch_target_pos(candidate);

    if (target_pos >= 0) {
        ship_thread_t* blocker =
            app_active_at_position(target_pos);

        if (blocker != 0 &&
            !app_is_patrol(blocker)) {

            int blocker_ticks =
                app_estimated_remaining_ticks(blocker);

            if (candidate_ticks < blocker_ticks) {
                victim = blocker;
                reason = "SRTN_POS";
            }
        }
    }

    /*
     * Caso 2:
     * El canal está lleno.
     * Se expulsa el activo con mayor remaining_estimated_ticks
     * si el candidato es mejor.
     */
    if (victim == 0 &&
        canal_active_count(&canal) >= CANAL_MAX_ACTIVE) {

        ship_thread_t* worst =
            app_worst_active_by_srtn();

        if (worst != 0) {
            int worst_ticks =
                app_estimated_remaining_ticks(worst);

            if (candidate_ticks < worst_ticks) {
                victim = worst;
                reason = "SRTN_CAPACITY";
            }
        }
    }

    if (victim == 0) {
        return 0;
    }

    os_logf(
        "PREEMPT: tick=%d barco=%d reason=%s replaced_by=%d rem=%d>%d",
        tick,
        victim->ship.id,
        reason,
        candidate->ship.id,
        app_estimated_remaining_ticks(victim),
        candidate_ticks
    );

    if (!canal_suspend_ship(
            &canal,
            victim,
            tick,
            reason
        )) {
        return 0;
    }

    ship_scheduler_add(victim);

    return 1;
}


/**
 * @brief **[CALENDARIZACIÓN — SRTN]** Aplica preempción repetida hasta estabilizar el canal.
 *
 * @details
 * Llama `app_srtn_preempt_once()` hasta `CANAL_MAX_ACTIVE` veces por tick.
 * El límite garantiza terminación aunque varias expulsiones abran huecos sucesivos.
 *
 * @return Número de preempciones realizadas en este tick.
 */
static int app_apply_srtn_preemption(void) {
    int count = 0;

    if (ship_scheduler_get_policy() != SHIP_SCHED_SRTN) {
        return 0;
    }

    for (int guard = 0; guard < CANAL_MAX_ACTIVE; guard++) {
        if (!app_srtn_preempt_once()) {
            break;
        }

        count++;
    }

    return count;
}

/**
 * @brief **[CALENDARIZACIÓN — PRIORITY]** Una iteración de preempción por prioridad estática.
 *
 * @details
 * Criterio: el candidato en cola tiene **mayor** `ship.priority` (entero más alto)
 * que la víctima elegida. Dos escenarios:
 * - **PRIORITY_POS**: la celda objetivo del candidato está ocupada por un barco de
 *   menor prioridad → se suspende el ocupante.
 * - **PRIORITY_CAPACITY**: `canal_active_count >= CANAL_MAX_ACTIVE` → se suspende el
 *   activo de **menor** prioridad (`app_worst_active_by_priority`) si el candidato la supera.
 *
 * @par Separación scheduler vs app
 * El scheduler ordena la cola por prioridad; esta función resuelve el conflicto cuando
 * el canal físico está lleno o la celda de entrada/restauración está bloqueada.
 *
 * @par Patrullas
 * Si hay patrulla dentro o esperando, esta preempción “normal” no corre (RTO primero).
 *
 * @return 1 si hubo expulsión y re-encolado; 0 en caso contrario.
 */
static int app_priority_preempt_once(void) {
    if (ship_scheduler_get_policy() != SHIP_SCHED_PRIORITY) {
        return 0;
    }

    /*
     * Las patrullas dominan el sistema.
     * No mezclamos esta preempción normal con la regla RTO.
     */
    if (app_active_patrol_direction() != FLOW_DIR_NONE ||
        ship_scheduler_has_patrol_waiting()) {
        return 0;
    }

    /*
     * Consultar dirección sin mutar flow real.
     */
    flow_control_t flow_copy = canal.flow;

    int dir = ship_scheduler_select_direction(
        &flow_copy,
        tick
    );

    if (dir == FLOW_DIR_NONE) {
        return 0;
    }

    ship_thread_t* candidate =
        ship_scheduler_peek_next_in_direction(dir);

    if (candidate == 0) {
        return 0;
    }

    if (app_is_patrol(candidate)) {
        return 0;
    }

    /*
     * Si ya puede entrar/restaurarse, no hace falta preemptar.
     * app_admit_ships_to_canal() lo meterá normalmente.
     */
    if (canal_can_accept(&canal, candidate)) {
        return 0;
    }

    /*
     * Si hay barcos dentro, no se mezcla dirección contraria.
     * Priority no debe romper el flow_control.
     */
    if (canal_active_count(&canal) > 0 &&
        canal.active_direction != FLOW_DIR_NONE &&
        canal.active_direction != (int)candidate->ship.direction) {
        return 0;
    }

    ship_thread_t* victim = 0;
    const char* reason = 0;

    /*
     * Caso 1:
     * El candidato quiere restaurarse/entrar en una posición ocupada.
     * Si el ocupante tiene menor prioridad, se apropia esa posición.
     */
    int target_pos = app_dispatch_target_pos(candidate);

    if (target_pos >= 0) {
        ship_thread_t* blocker =
            app_active_at_position(target_pos);

        if (blocker != 0 &&
            !app_is_patrol(blocker) &&
            blocker->ship.priority < candidate->ship.priority) {

            victim = blocker;
            reason = "PRIORITY_POS";
        }
    }

    /*
     * Caso 2:
     * El canal está lleno.
     * Se expulsa el peor activo si tiene menor prioridad que el candidato.
     */
    if (victim == 0 &&
        canal_active_count(&canal) >= CANAL_MAX_ACTIVE) {

        ship_thread_t* worst =
            app_worst_active_by_priority();

        if (worst != 0 &&
            worst->ship.priority < candidate->ship.priority) {

            victim = worst;
            reason = "PRIORITY_CAPACITY";
        }
    }

    if (victim == 0) {
        return 0;
    }

    os_logf(
        "PREEMPT: tick=%d barco=%d reason=%s replaced_by=%d prio=%d>%d",
        tick,
        victim->ship.id,
        reason,
        candidate->ship.id,
        candidate->ship.priority,
        victim->ship.priority
    );

    if (!canal_suspend_ship(
            &canal,
            victim,
            tick,
            reason
        )) {
        return 0;
    }

    ship_scheduler_add(victim);

    return 1;
}


/**
 * @brief **[CALENDARIZACIÓN — PRIORITY]** Bucle de preempción por prioridad en el tick.
 *
 * @return Número de expulsiones exitosas en esta invocación.
 */
static int app_apply_priority_preemption(void) {
    int count = 0;

    if (ship_scheduler_get_policy() != SHIP_SCHED_PRIORITY) {
        return 0;
    }

    /*
     * Límite defensivo para evitar loops infinitos.
     */
    for (int guard = 0; guard < CANAL_MAX_ACTIVE; guard++) {
        if (!app_priority_preempt_once()) {
            break;
        }

        count++;
    }

    return count;
}


/**
 * @brief **[EDF]** Activo con deadline absoluto **más lejano** (candidato a víctima).
 *
 * @details
 * Entre barcos con `abs_deadline > 0`, elige el máximo `abs_deadline`.
 * Patrullas excluidas (regla RTO separada).
 *
 * @return PCB víctima potencial, o `NULL`.
 */
static ship_thread_t* app_worst_active_by_edf(void) {
    ship_thread_t* worst = 0;
    int worst_deadline = -1;

    int n = canal_active_count(&canal);

    for (int i = 0; i < n; i++) {
        ship_thread_t* p = canal_active_at(&canal, i);

        if (p == 0) continue;

        /*
         * Las patrullas tienen su propia regla RTO/HARD.
         */
        if (app_is_patrol(p)) {
            continue;
        }

        int d = p->thread.abs_deadline;

        if (d <= 0) {
            continue;
        }

        if (worst == 0 || d > worst_deadline) {
            worst = p;
            worst_deadline = d;
        }
    }

    return worst;
}

/**
 * @brief **[CALENDARIZACIÓN — EDF]** Una iteración de preempción por Earliest Deadline First.
 *
 * @details
 * Compara `candidate->thread.abs_deadline` con el del ocupante de la celda objetivo
 * o con el peor activo si el canal está lleno. Solo preempta si el candidato tiene
 * deadline **estrictamente menor** (más urgente).
 *
 * @par Relación con admisión EDF
 * `ship_scheduler_submit` ya rechaza tareas si \( \sum C/T > 1 \). Esta función
 * resuelve conflictos **espaciales** cuando varios trabajos compiten por celdas
 * limitadas (`CANAL_MAX_ACTIVE`), no sobrecarga de CPU abstracta.
 *
 * @return 1 si suspendió víctima y la re-encoló; 0 si no aplicó.
 */
static int app_edf_preempt_once(void) {
    if (ship_scheduler_get_policy() != SHIP_SCHED_EDF) {
        return 0;
    }

    /*
     * No mezclar EDF normal con patrullas.
     */
    if (app_active_patrol_direction() != FLOW_DIR_NONE ||
        ship_scheduler_has_patrol_waiting()) {
        return 0;
    }

    flow_control_t flow_copy = canal.flow;

    int dir = ship_scheduler_select_direction(
        &flow_copy,
        tick
    );

    if (dir == FLOW_DIR_NONE) {
        return 0;
    }

    ship_thread_t* candidate =
        ship_scheduler_peek_next_in_direction(dir);

    if (candidate == 0) {
        return 0;
    }

    if (app_is_patrol(candidate)) {
        return 0;
    }

    if (candidate->thread.abs_deadline <= 0) {
        return 0;
    }

    /*
     * Si puede entrar/restaurar sin expulsar a nadie,
     * no hacemos preempción. La admisión normal lo mete.
     */
    if (canal_can_accept(&canal, candidate)) {
        return 0;
    }

    /*
     * No romper dirección activa del canal.
     */
    if (canal_active_count(&canal) > 0 &&
        canal.active_direction != FLOW_DIR_NONE &&
        canal.active_direction != (int)candidate->ship.direction) {
        return 0;
    }

    ship_thread_t* victim = 0;
    const char* reason = 0;

    /*
     * Caso 1:
     * El candidato necesita una posición ocupada.
     * Si el ocupante tiene deadline más lejano, se suspende.
     */
    int target_pos = app_dispatch_target_pos(candidate);

    if (target_pos >= 0) {
        ship_thread_t* blocker =
            app_active_at_position(target_pos);

        if (blocker != 0 &&
            !app_is_patrol(blocker) &&
            blocker->thread.abs_deadline > candidate->thread.abs_deadline) {

            victim = blocker;
            reason = "EDF_POS";
        }
    }

    /*
     * Caso 2:
     * Canal lleno. Se expulsa el activo menos urgente.
     */
    if (victim == 0 &&
        canal_active_count(&canal) >= CANAL_MAX_ACTIVE) {

        ship_thread_t* worst =
            app_worst_active_by_edf();

        if (worst != 0 &&
            worst->thread.abs_deadline > candidate->thread.abs_deadline) {

            victim = worst;
            reason = "EDF_CAPACITY";
        }
    }

    if (victim == 0) {
        return 0;
    }

    os_logf(
        "PREEMPT: tick=%d barco=%d reason=%s replaced_by=%d deadline=%d>%d",
        tick,
        victim->ship.id,
        reason,
        candidate->ship.id,
        victim->thread.abs_deadline,
        candidate->thread.abs_deadline
    );

    if (!canal_suspend_ship(
            &canal,
            victim,
            tick,
            reason
        )) {
        return 0;
    }

    ship_scheduler_add(victim);

    return 1;
}

/**
 * @brief **[CALENDARIZACIÓN — EDF]** Bucle de preempción EDF (máx. `CANAL_MAX_ACTIVE` pasos).
 * @return Cantidad de preempciones en el tick.
 */
static int app_apply_edf_preemption(void) {
    int count = 0;

    if (ship_scheduler_get_policy() != SHIP_SCHED_EDF) {
        return 0;
    }

    for (int guard = 0; guard < CANAL_MAX_ACTIVE; guard++) {
        if (!app_edf_preempt_once()) {
            break;
        }

        count++;
    }

    return count;
}

/**
 * @brief **[PRIORITY]** Activo de **menor** `ship.priority` dentro del canal.
 *
 * @details Víctima típica cuando el canal está lleno y llega un candidato más prioritario.
 * Patrullas nunca se eligen como “peor normal”.
 *
 * @return PCB con menor prioridad entre activos, o `NULL`.
 */
static ship_thread_t* app_worst_active_by_priority(void) {
    ship_thread_t* worst = 0;
    int n = canal_active_count(&canal);

    for (int i = 0; i < n; i++) {
        ship_thread_t* p = canal_active_at(&canal, i);
        if (p == 0) continue;

        if (app_is_patrol(p)) {
            /*
             * No expulsar patrullas como "peor normal".
             */
            continue;
        }

        if (worst == 0 ||
            p->ship.priority < worst->ship.priority) {
            worst = p;
        }
    }

    return worst;
}

/**
 * @brief **[CALENDARIZACIÓN — EDF]** Diagnóstico de violaciones de deadline (logging).
 *
 * @details
 * Recorre todos los PCBs sometidos; si `tick > abs_deadline` y el barco no terminó,
 * emite `EDF_MISS`. No altera estados: es observabilidad para defensa/experimentos.
 *
 * @note Debe llamarse bajo `os_sync_lock` para lectura consistente de deadlines.
 */
static void app_check_deadline_misses(void) {
    if (ship_scheduler_get_policy() != SHIP_SCHED_EDF) {
        return;
    }

    for (int i = 0; i < ship_thread_count; i++) {
        ship_thread_t* pcb = &ship_threads[i];

        if (!submitted[i]) {
            continue;
        }

        if (pcb->thread.state == UL_THREAD_DONE ||
            pcb->ship.state == STATE_DONE) {
            continue;
        }

        if (pcb->thread.abs_deadline <= 0) {
            continue;
        }

        if (tick > pcb->thread.abs_deadline) {
            os_logf(
                "EDF_MISS: barco=%d tick=%d deadline=%d reason=deadline_expired",
                pcb->ship.id,
                tick,
                pcb->thread.abs_deadline
            );
        }
    }
}

/**
 * @brief Puente entre arribo y scheduler: somete tarea o marca fallo terminal.
 *
 * @details
 * - Éxito: `ship_scheduler_submit` encola y calcula deadlines (EDF/patrulla).
 * - Fallo (típ. EDF overload): marca DONE, limpia vTask, permite que `app_is_done` avance.
 *
 * @param pcb Barco a someter.
 * @param now_ticks Tick de arribo (usualmente `tick` global).
 * @return 1 si aceptado, 0 si rechazado.
 */
static int submit_or_log(
    ship_thread_t* pcb,
    int now_ticks
) {
    if (pcb == 0) {
        return 0;
    }

    if (!ship_scheduler_submit(pcb, now_ticks, canal.running)) {
        os_logf("APP: tarea rechazada (barco=%d)", pcb->ship.id);

        /*
         * Una tarea rechazada por EDF no va a entrar al canal.
         * Se marca como terminal para que app_is_done() pueda finalizar.
         */
        pcb->thread.state = UL_THREAD_DONE;
        pcb->ship.state = STATE_DONE;
        pcb->canal_pos = -1;

        cleanup_finished_ship_task(pcb);

        return 0;
    }

    return 1;
}

/**
 * @brief **[LIBERACIÓN DE TAREAS]** Somete barcos cuyo `arrival_time` coincide con el tick.
 *
 * @details
 * Equivalente a “release” en tiempo real: hasta este momento el barco no existía
 * para el scheduler. Tras `submit_or_log`, el barco pasa a cola READY de su dirección.
 *
 * @param tick Tick lógico de arribo a evaluar (en `app_loop` coincide con el contador global).
 *
 * @note Se invoca con `tick==0` al final de `app_init` para arribos inmediatos.
 */
static void process_arrivals(int tick) {
    for (int i = 0; i < ship_thread_count; i++) {
        if (submitted[i]) continue;
        if (ship_threads[i].thread.arrival_time != tick) continue;

        os_logf("APP: arribo del barco %d", ship_threads[i].ship.id);

        submitted[i] = 1;

        if (!submit_or_log(&ship_threads[i], tick)) {
            os_logf(
                "APP: barco %d queda fuera de la simulación",
                ship_threads[i].ship.id
            );
        }
    }
}

/**
 * @brief Construye PCBs desde configuración: límites por dirección, hilos y parámetros RT.
 *
 * @details
 * Por cada barco válido en `cfg->ships[]`:
 * 1. `ship_create` + `ship_thread_init_from_ship` (WCET/period opcionales).
 * 2. `create_ship_task` — **creación de hilo** antes del primer tick.
 * Respeta `APP_MAX_SHIPS_PER_DIR` por sentido y `APP_MAX_TOTAL_SHIPS` global.
 *
 * @param cfg Configuración efectiva (no NULL).
 * @return Cantidad de barcos creados en `ship_threads[]`.
 */
static int build_from_config(const app_config_t* cfg) {
    if (cfg == 0) return 0;

    /* Límite académico: máximo de barcos por extremo del canal. */
    int left_count = 0;
    int right_count = 0;
    int created = 0;

    int requested = cfg->ship_count;
    if (requested < 0) requested = 0;
    if (requested > APP_MAX_TOTAL_SHIPS) {
        os_logf(
            "APP: ship_count=%d excede el máximo (%d), se truncará",
            cfg->ship_count,
            APP_MAX_TOTAL_SHIPS
        );
        requested = APP_MAX_TOTAL_SHIPS;
    }

    for (int i = 0; i < APP_MAX_TOTAL_SHIPS; i++) {
        submitted[i] = 0;
    }

    for (int i = 0; i < requested; i++) {
        const app_ship_config_t* sc = &cfg->ships[i];

        if (sc->direction == DIR_LEFT_TO_RIGHT) {
            if (left_count >= APP_MAX_SHIPS_PER_DIR) {
                os_logf(
                    "APP: se ignora barco %d (máximo %d por IZQUIERDA)",
                    sc->id,
                    APP_MAX_SHIPS_PER_DIR
                );
                continue;
            }
            left_count++;
        } else if (sc->direction == DIR_RIGHT_TO_LEFT) {
            if (right_count >= APP_MAX_SHIPS_PER_DIR) {
                os_logf(
                    "APP: se ignora barco %d (máximo %d por DERECHA)",
                    sc->id,
                    APP_MAX_SHIPS_PER_DIR
                );
                continue;
            }
            right_count++;
        } else {
            os_logf("APP: se ignora barco %d (dirección inválida)", sc->id);
            continue;
        }

        // El barco se crea a partir de parámetros ya sanitizados.
        ship_t ship = ship_create(
            sc->id,
            sc->direction,
            sc->priority,
            sc->speed,
            cfg->canal_length
        );

        int deadline_ticks = (sc->deadline_ticks > 0)
            ? sc->deadline_ticks
            : 1;

        ship_thread_init_from_ship(
            &ship_threads[created],
            &ship,
            sc->arrival_time_ticks,
            deadline_ticks
        );

        if (sc->wcet_ticks > 0) {
            ship_threads[created].thread.wcet_ticks = sc->wcet_ticks;
        }
        if (sc->period_ticks > 0) {
            ship_threads[created].thread.period_ticks = sc->period_ticks;
        }

        ship_print(&ship_threads[created].ship);

        // Punto 1 del refactor: crear la vTask del barco (si aplica).
        
        //se comenta temporalmente [DEBBUG]
        os_logf("ANTES create_ship_task");
        create_ship_task(&ship_threads[created]);
        os_logf("APP: despues create_ship_task barco=%d", ship_threads[created].ship.id);

        created++;
    }

    return created;
}

/**
 * @brief **[CREACIÓN DE HILOS]** Crea la vTask/pthread estática de un barco.
 *
 * @details
 * Punto central del modelo concurrente:
 * 1. Asocia `pcb->canal_ctx` al canal global.
 * 2. Configura `thread.entry = ship_task` y `thread.arg = pcb`.
 * 3. En ESP32: stack/TCB estáticos (`task_stack`, `task_tcb`) y `core_id`.
 * 4. Llama `ul_thread_backend_create_static_pinned()` — crea FreeRTOS task o pthread.
 *
 * La tarea nace dormida; el scheduler la despierta con `ship_scheduler_wake_ship()`.
 *
 * @param pcb PCB del barco (debe estar inicializado con `ship_thread_init_from_ship`).
 *
 * @attention No crea dos veces: si `backend_handle != 0`, retorna sin hacer nada.
 *
 * @par Parámetros de creación (ESP32)
 * - `SHIP_TASK_STACK_BYTES`: tamaño de pila.
 * - Prioridad FreeRTOS fija `1` en la llamada ULT.
 * - `core_id` desde `pcb->core_id` (memoria estática `task_stack` / `task_tcb`).
 */
static void create_ship_task(ship_thread_t* pcb) {
    if (pcb == 0) return;
    if (pcb->thread.backend_handle != 0) return;

    pcb->canal_ctx = (void*)&canal;

    /* Punto de entrada del hilo: un paso de canal por cada wake del scheduler. */
    pcb->thread.entry = ship_task;
    pcb->thread.arg = (void*)pcb;
    pcb->thread.user_data = (void*)pcb;

    char task_name[16];
    (void)snprintf(task_name, sizeof(task_name), "ship_%d", pcb->ship.id);

#if defined(ARDUINO)
    int core_id = pcb->core_id;
    void* stack_buffer = pcb->task_stack;
    void* task_buffer = &pcb->task_tcb;
#else
    int core_id = -1;
    void* stack_buffer = 0;
    void* task_buffer = 0;
#endif

    /*
     * ========================================================================
     *  CREACIÓN REAL DEL HILO (FreeRTOS xTaskCreateStatic / pthread en PC)
     * ========================================================================
     */
    int ok = ul_thread_backend_create_static_pinned(
        &pcb->thread,
        task_name,
        SHIP_TASK_STACK_BYTES,
        1,
        core_id,
        stack_buffer,
        task_buffer
    );

    if (!ok) {
        os_logf(
            "APP: no se pudo crear task para barco=%d",
            pcb->ship.id
        );
    }
}



/**
 * @brief Destruye el backend de hilo (vTask/pthread) de un barco terminado o rechazado.
 *
 * @details Libera recursos de plataforma; el PCB puede permanecer en `ship_threads[]`
 * hasta que `app_is_done` confirme fin de simulación.
 *
 * @param pcb PCB cuyo `backend_handle` debe eliminarse.
 */
static void cleanup_finished_ship_task(ship_thread_t* pcb) {
    if (pcb == 0) return;

    if (pcb->thread.backend_handle != 0) {
        ul_thread_backend_delete(&pcb->thread);
    }
}

/**
 * @brief **[PROTECCIÓN DE RECURSOS + I/O]** Publica estado a plataforma, LEDs y OLED.
 *
 * @details
 * Secuencia de bloqueos (orden importante para defensa):
 * 1. `os_sync_lock()` — exclusión global mientras se lee canal + scheduler.
 * 2. `platform_set_canal_direction` / `ship_scheduler_update_leds` (snapshots de colas).
 * 3. `canal_lock_all_cells()` — mutex **por celda** en ESP32 para recorrer activos.
 * 4. Construye `oled_canal_snapshot_list_t` desde `canal.active[]`.
 * 5. `canal_unlock_all_cells()` y `os_sync_unlock()`.
 * 6. `oled_canal_publish_snapshot_list` **fuera** del lock global (la tarea OLED tiene su mutex).
 *
 * @par Justificación
 * Sin `os_sync`, `app_loop` podría mutar `active[]` mientras se arma el snapshot.
 * Sin `canal_lock_all_cells`, `ship_task` podría mover `cells[]` entre lecturas de posición.
 */
static void app_update_outputs(void) {
    oled_canal_snapshot_list_t list;
    int canal_len = 0;

    list.count = 0;

    /* --- Inicio sección crítica global (scheduler + lista active) --- */
    os_sync_lock();

    platform_set_canal_direction(canal_get_active_direction(&canal));

    ship_scheduler_update_leds();

    canal_len = canal.length;

    /* --- Mutex fino: todas las celdas del canal (ESP32) --- */
    canal_lock_all_cells(&canal);

    int n = canal_active_count(&canal);

    if (n > OLED_CANAL_MAX_SHIPS) {
        n = OLED_CANAL_MAX_SHIPS;
    }

    for (int i = 0; i < n; i++) {
        ship_thread_t* pcb = canal_active_at(&canal, i);

        if (pcb == 0) continue;
        if (pcb->canal_pos < 0) continue;

        oled_ship_snapshot_t* s = &list.ships[list.count];

        s->id = pcb->ship.id;
        s->direction = pcb->ship.direction;
        s->priority = pcb->ship.priority;
        s->speed = pcb->ship.speed;

        s->canal_pos = pcb->canal_pos;

        s->total_time = pcb->ship.remaining_time;
        s->remaining_time = pcb->thread.remaining_time;
        s->quantum = pcb->thread.quantum;

        s->ship_state = pcb->ship.state;
        s->thread_state = pcb->thread.state;

        list.count++;

        if (list.count >= OLED_CANAL_MAX_SHIPS) {
            break;
        }
    }

    canal_unlock_all_cells(&canal);

    /* --- Fin sección crítica global --- */
    os_sync_unlock();

    /* Publicación asíncrona: la tarea OLED tiene su propio mutex interno. */
    oled_canal_publish_snapshot_list(
        canal_len,
        &list
    );
}

#if defined(ARDUINO)
/**
 * @brief **[SEGURIDAD / SENSOR]** Evacúa todo el canal y re-encola barcos (reset de progreso).
 *
 * @details
 * Ejecutado bajo intrusión ultrasónica. Toma `os_sync_lock` para:
 * - Sacar todos los barcos con `canal_pos >= 0` y resetear distancia/quantum.
 * - Vaciar `cells[]`, `active[]` y contadores de `flow_control`.
 * - Limpiar flag `g_intrusion_evac_pending`.
 *
 * @attention No usa `canal_suspend_ship` celda a celda: es evacuación de emergencia.
 */
static void app_evict_canal_and_requeue_all(void) {
    os_sync_lock();

    // 1) Remove every ship currently in the canal and requeue it by direction,
    // resetting ALL canal progress.
    for (int i = 0; i < ship_thread_count; i++) {
        ship_thread_t* pcb = &ship_threads[i];

        if (pcb->canal_pos < 0) {
            continue;
        }

        // Reset progress/state within canal.
        pcb->canal_pos = -1;
        pcb->last_move_result = 0;
        pcb->blocked_by_id = -1;

        pcb->thread.remaining_time = pcb->ship.remaining_time;
        pcb->thread.quantum = 0;

        // If this ship was marked as "current" by the dispatcher, clear it.
        ship_dispatcher_on_finished(pcb);

        // Re-queue as READY (ship_scheduler_add sets READY/STATE_READY).
        (void)ship_scheduler_add(pcb);
    }

    // 2) Clear canal physical state.
    for (int i = 0; i < canal.length; i++) {
        canal.cells[i] = -1;
    }

    canal.active_count = 0;
    canal.active_direction = FLOW_DIR_NONE;

    for (int i = 0; i < CANAL_MAX_ACTIVE; i++) {
        canal.active[i] = 0;
    }

    canal.has_running = 0;
    canal.running = 0;

    // 3) Reset flow-control runtime state without losing configuration.
    canal.flow.ships_inside = 0;
    canal.flow.active_direction = FLOW_DIR_NONE;
    canal.flow.passed_left = 0;
    canal.flow.passed_right = 0;

    __atomic_store_n(&g_intrusion_evac_pending, 0, __ATOMIC_RELAXED);

    os_sync_unlock();

    os_log("SENSOR: intrusión activa — canal evacuado");
    app_update_outputs();
}

/**
 * @brief Pausa la simulación mientras hay intrusión: evacúa una vez y no avanza ticks.
 */
static void app_handle_intrusion_pause(void) {
    /* Una evacuación por flanco de activación (evita reentradas). */
    if (__atomic_load_n(&g_intrusion_evac_pending, __ATOMIC_RELAXED)) {
        app_evict_canal_and_requeue_all();
    }

    // Full suspension while active: no admissions, no moves, no tick advance.
    // Keep CPU usage low.
    platform_delay_ms(10);
}
#endif

/**
 * @brief Inicialización única del experimento (llamar desde `setup` o `main` sim).
 *
 * @details Orden de dependencias:
 * 1. Config efectiva y `os_sync_init`.
 * 2. `canal_init` + parámetros de `flow_control` (equidad/letrero).
 * 3. Tareas I/O: OLED y LEDs (hilos auxiliares).
 * 4. `ship_scheduler_init(policy)` — **calendarizador de colas**.
 * 5. `build_from_config` — PCBs + `create_ship_task` por barco.
 * 6. `process_arrivals(0)` y primer `app_update_outputs`.
 */
void app_init() {
    tick = 0;
    finished_ship_count = 0;
    app_config_t cfg;
    app_config_get_effective(&cfg);

    tick_delay_ms = (cfg.tick_delay_ms > 0) ? cfg.tick_delay_ms : 1000;

    os_sync_init();

    os_log("APP: inicializando (config + scheduler + canal)");
    os_logf("APP: modo de canal=%s", sched_policy_to_str(cfg.policy));
    os_logf("APP: tick_delay_ms=%d", tick_delay_ms);

    int canal_len = (cfg.canal_length > 0) ? cfg.canal_length : 100;

    canal_init(
        &canal,
        canal_len,
        cfg.flow.flow_policy
    );

    if (cfg.flow.flow_policy == modo_equidad) {
        flow_control_configurar_modo_equidad(
            &canal.flow,
            cfg.flow.fairness_w
        );
    } else if (cfg.flow.flow_policy == modo_letrero) {
        flow_control_configurar_modo_letrero(
            &canal.flow,
            cfg.flow.sign_interval_ticks,
            tick
        );
    }

    oled_canal_init(canal_len);


    oled_canal_task_config_t oled_cfg;
    oled_cfg.core_id = 1;
    oled_cfg.priority = 1;
    oled_canal_start_task(&oled_cfg);

    leds_cola_task_config_t leds_cfg;
    leds_cfg.core_id = 1;
    leds_cfg.priority = 1;
    leds_cola_start_tasks(&leds_cfg);

    ship_scheduler_init(cfg.policy, &cfg.scheduler);

    ship_thread_count = build_from_config(&cfg);
    os_logf("APP: barcos configurados=%d", ship_thread_count);

    process_arrivals(0);

    app_update_outputs();
    
    #if defined(ARDUINO)
        platform_ultrasonic_start();
    #endif
}

/**
 * @brief Espera temporal entre sub-pasos o al final del tick.
 *
 * @param ms Milisegundos (`platform_delay_ms`); si `ms <= 0`, cede CPU con `yield`.
 */
static void app_wait_or_yield(int ms) {
    if (ms > 0) {
        platform_delay_ms(ms);
    } else {
        ul_thread_backend_yield();
    }
}


/**
 * @brief **[ADMISIÓN AL CANAL]** Transfiere barcos de colas del scheduler al canal físico.
 *
 * @details
 * Política de admisión en tres niveles (jerarquía estricta):
 *
 * **Nivel A — Patrulla activa** (`app_active_patrol_direction`):
 * - Solo se consideran candidatos de ese sentido.
 * - Si hay patrulla esperando al otro lado, se bloquean barcos normales del lado activo.
 * - Bucle: peek → `canal_can_accept` → take → `ship_dispatcher_dispatch_to_canal`.
 *
 * **Nivel B — Patrulla en cola, canal vacío**:
 * - `ship_scheduler_select_patrol_direction` elige la más urgente (RTO).
 * - Un solo ingreso determinístico si `canal_is_free`.
 *
 * **Nivel C — Tráfico normal**:
 * - `ship_scheduler_select_direction(&canal.flow, tick)` integra equidad/letrero/tico.
 * - Respeta FIFO/SJF/… vía `peek/take_next_in_direction` en el scheduler.
 * - Si aparece patrulla en peek, se detiene (pasa a nivel B en tick siguiente).
 *
 * @par Calendarización RR
 * Si `SHIP_SCHED_RR` y `rr_dispatched_this_tick`, retorna 0: **un despacho por tick**.
 *
 * @par Políticas sin preempción aquí
 * FIFO y SJF no tienen `app_*_preempt_once`; solo entran si hay hueco/celda libre.
 * SRTN/EDF/PRIORITY pueden haber abierto hueco en la fase previa de preempción.
 *
 * @return Cantidad de barcos admitidos en esta llamada.
 *
 * @pre Debe invocarse bajo `os_sync_lock` desde `app_loop`.
 */
static int app_admit_ships_to_canal(void) {
    int admitted = 0;
    /* RR: a lo sumo un barco nuevo al canal por tick lógico. */
    if (ship_scheduler_get_policy() == SHIP_SCHED_RR &&
    rr_dispatched_this_tick) {
    return 0;
}
    /*
     * 1. Primero se revisa si ya hay una patrulla activa.
     *
     * Mientras una patrulla esté dentro, domina la política RTO.
     */
    int active_patrol_dir = app_active_patrol_direction();

    if (active_patrol_dir != FLOW_DIR_NONE) {
        int opposite_dir = app_opposite_direction(active_patrol_dir);

        int opposite_patrol_waiting =
            ship_scheduler_has_patrol_waiting_in_direction(opposite_dir);

        for (;;) {
            ship_thread_t* candidate =
                ship_scheduler_peek_next_in_direction(active_patrol_dir);

            if (candidate == 0) {
                break;
            }

            /*
             * Si hay patrulla esperando del lado contrario,
             * solo pueden entrar patrullas de la misma dirección.
             */
            if (opposite_patrol_waiting &&
                !app_is_patrol(candidate)) {

                break;
            }

            /*
             * Si no hay patrulla esperando del lado contrario,
             * pueden entrar barcos normales o patrullas de la misma dirección.
             *
             * canal_can_accept() mantiene:
             * - misma dirección
             * - celda de entrada libre
             * - límite de activos
             */
            if (!canal_can_accept(&canal, candidate)) {
                break;
            }

            candidate =
                ship_scheduler_take_next_in_direction(active_patrol_dir);

            if (candidate == 0) {
                break;
            }

            ship_dispatcher_dispatch_to_canal(
                &canal,
                candidate,
                tick
            );

            admitted++;

            if (ship_scheduler_get_policy() == SHIP_SCHED_RR) {
                rr_dispatched_this_tick = 1;
                break;
            }
        }

        return admitted;
    }

    /*
     * 2. Si no hay patrulla activa, pero hay patrulla esperando,
     * la patrulla tiene prioridad sobre Equidad/Letrero/Tico.
     */
    if (ship_scheduler_has_patrol_waiting()) {
        int patrol_dir = ship_scheduler_select_patrol_direction();

        if (patrol_dir == FLOW_DIR_NONE) {
            return 0;
        }

        /*
         * La primera patrulla solo entra cuando el canal está vacío.
         * Esto garantiza tiempo determinístico.
         */
        if (!canal_is_free(&canal)) {
            return 0;
        }

        ship_thread_t* candidate =
            ship_scheduler_peek_next_in_direction(patrol_dir);

        if (candidate == 0) {
            return 0;
        }

        /*
         * Defensa: debe ser patrulla, porque peek prioriza patrullas.
         */
        if (!app_is_patrol(candidate)) {
            return 0;
        }

        if (!canal_can_accept(&canal, candidate)) {
            return 0;
        }

        candidate =
            ship_scheduler_take_next_in_direction(patrol_dir);

        if (candidate == 0) {
            return 0;
        }

        ship_dispatcher_dispatch_to_canal(
                &canal,
                candidate,
                tick
            );

            admitted++;
            if (ship_scheduler_get_policy() == SHIP_SCHED_RR) {
                rr_dispatched_this_tick = 1;
            }

            return admitted;
    }

    /*
     * 3. Si no hay patrullas activas ni esperando,
     * se usa el flujo normal del canal.
     */
    for (;;) {
        int dir = ship_scheduler_select_direction(
            &canal.flow,
            tick
        );

        if (dir == FLOW_DIR_NONE) {
            break;
        }

        ship_thread_t* candidate =
            ship_scheduler_peek_next_in_direction(dir);

        if (candidate == 0) {
            break;
        }

        /*
         * Defensa:
         * Si aparece una patrulla aquí, se detiene el flujo normal.
         */
        if (app_is_patrol(candidate)) {
            break;
        }

        if (!canal_can_accept(&canal, candidate)) {
            break;
        }

        candidate =
            ship_scheduler_take_next_in_direction(dir);

        if (candidate == 0) {
            break;
        }

            ship_dispatcher_dispatch_to_canal(
                &canal,
                candidate,
                tick
            );

            admitted++;

            if (ship_scheduler_get_policy() == SHIP_SCHED_RR) {
                rr_dispatched_this_tick = 1;
                break;
            }

    }

    return admitted;
}


/**
 * @brief Copia punteros a activos ordenados “de adelante hacia atrás”.
 *
 * @details
 * Toma `os_sync_lock`, llama `canal_sort_active_front_to_back` y llena `out[]`.
 * Usado por `app_step_active_ships` para iterar sin mantener el lock durante waits.
 *
 * @param out Buffer de salida de PCBs.
 * @param max_out Capacidad de `out`.
 * @return Número de activos copiados.
 */
static int app_snapshot_active_ships(
    ship_thread_t** out,
    int max_out
) {
    if (out == 0 || max_out <= 0) return 0;

    int count = 0;

    os_sync_lock();

    canal_sort_active_front_to_back(&canal);

    int n = canal_active_count(&canal);

    if (n > max_out) {
        n = max_out;
    }

    for (int i = 0; i < n; i++) {
        ship_thread_t* pcb = canal_active_at(&canal, i);

        if (pcb == 0) continue;

        out[count] = pcb;
        count++;
    }

    os_sync_unlock();

    return count;
}

/**
 * @brief **[EJECUCIÓN CONCURRENTE]** Avanza barcos en el canal vía wake/sleep de hilos.
 *
 * @details
 * Modelo “CPU simulada”:
 * - Divide el tick en `max_speed` sub-intervalos según la velocidad máxima presente.
 * - Cada barco se mueve solo en los sub-pasos que le corresponden (`moves_before/after`).
 * - Si `canal_can_advance` falla, actualiza `blocked_by_id` bajo `os_sync_lock` breve.
 * - Si puede avanzar: `ship_scheduler_wake_ship` + `wait_step_done` (handshake).
 *
 * @par Protección
 * - **No** se mantiene `os_sync_lock` durante `wait_step_done` (evita deadlock con `ship_task`).
 * - `ship_task` toma `os_sync_lock` solo para actualizar PCB y llama `canal_avanzar_una_pos`
 *   (mutex de celdas internamente en ESP32).
 *
 * @par Calendarización RR
 * Tras movimiento exitoso, `app_after_successful_step` puede preemptar por quantum.
 */
static void app_step_active_ships(void) {
    ship_thread_t* active[CANAL_MAX_ACTIVE];

    int count = app_snapshot_active_ships(
        active,
        CANAL_MAX_ACTIVE
    );

    if (count <= 0) {
        app_wait_or_yield(tick_delay_ms);
        return;
    }

    int max_speed = 1;

    for (int i = 0; i < count; i++) {
        if (active[i] != 0 && active[i]->ship.speed > max_speed) {
            max_speed = active[i]->ship.speed;
        }
    }

    if (max_speed <= 0) {
        max_speed = 1;
    }

    if (tick_delay_ms > 0 && max_speed > tick_delay_ms) {
        max_speed = tick_delay_ms;
    }

    int base_ms = 0;
    int rem_ms = 0;

    if (tick_delay_ms > 0) {
        base_ms = tick_delay_ms / max_speed;
        rem_ms = tick_delay_ms % max_speed;
    }

    for (int step = 0; step < max_speed; step++) {
        count = app_snapshot_active_ships(
            active,
            CANAL_MAX_ACTIVE
        );

        for (int i = 0; i < count; i++) {
            ship_thread_t* pcb = active[i];

            if (pcb == 0) continue;
            if (pcb->thread.state != UL_THREAD_RUNNING) continue;
            if (pcb->thread.remaining_time <= 0) continue;

            /*
             * Si el barco tiene speed menor al max_speed,
             * no se mueve en todos los substeps.
             */
            int ship_speed = pcb->ship.speed;

            if (ship_speed <= 0) {
                ship_speed = 1;
            }

            /*
            * Distribuye los movimientos durante el tick.
            *
            * Si max_speed = 10 y ship_speed = 5,
            * se moverá aproximadamente cada 2 substeps.
            *
            * Esto aproxima:
            *     mover_una_posicion cada tick / velocidad
            */
            int moves_before = (step * ship_speed) / max_speed;
            int moves_after = ((step + 1) * ship_speed) / max_speed;

            if (moves_after <= moves_before) {
                continue;
            }

            /*
             * No busy waiting:
             * si no puede avanzar, se marca bloqueado y no se despierta.
             */
            if (!canal_can_advance(&canal, pcb)) {
                os_sync_lock();

                pcb->last_move_result = 0;
                pcb->blocked_by_id = canal_blocker_id(&canal, pcb);

                os_sync_unlock();

                continue;
            }

            ship_scheduler_wake_ship(pcb);
            ul_thread_backend_wait_step_done(&pcb->thread);

            if (pcb->last_move_result == 1) {
                app_after_successful_step(pcb);
            }
        }

        if (step < max_speed - 1) {
            int slice_ms = base_ms + ((step < rem_ms) ? 1 : 0);
            app_wait_or_yield(slice_ms);
        }
    }
}


/**
 * @brief Retira barcos DONE del canal, notifica dispatcher y destruye vTasks.
 *
 * @details Invoca `canal_collect_finished` y por cada uno `ship_dispatcher_on_finished`
 * + `cleanup_finished_ship_task`. Debe ejecutarse bajo `os_sync_lock`.
 */
static void app_cleanup_finished_ships(void) {
    ship_thread_t* finished[CANAL_MAX_ACTIVE];

    int finished_count = canal_collect_finished(
        &canal,
        finished,
        CANAL_MAX_ACTIVE
    );

    for (int i = 0; i < finished_count; i++) {
        if (finished[i] == 0) continue;

        ship_dispatcher_on_finished(finished[i]);

        os_logf(
            "APP: barco %d finalizado (cleanup)",
            finished[i]->ship.id
        );

        cleanup_finished_ship_task(finished[i]);
    }
    finished_ship_count++;
}

/**
 * @brief **[BUCLE PRINCIPAL]** Ejecuta exactamente un tick de la simulación de barcos.
 *
 * @details
 * Diagrama de fases y locks:
 *
 * @code
 *  [ESP32: intrusión?] --> pausa (sin tick++)
 *
 *  os_sync_lock()
 *    process_arrivals()          // liberación / submit a colas
 *    app_apply_*_preemption()    // PRIORITY, SRTN, EDF (huecos en canal)
 *    app_admit_ships_to_canal()  // dispatcher → RUNNING en canal
 *  os_sync_unlock()
 *
 *  app_step_active_ships()       // SIN lock global: wake + wait_step_done
 *
 *  os_sync_lock()
 *    app_check_deadline_misses() // solo logging EDF
 *    app_cleanup_finished_ships()
 *    if (policy != RR) {         // segunda oportunidad de preempt/admit
 *        preemption + admit
 *    }
 *  os_sync_unlock()
 *
 *  app_update_outputs()          // lock propio + canal_lock_all_cells
 *  app_wait_or_yield(tick_delay_ms)
 *  tick++
 * @endcode
 *
 * @par Políticas y dónde actúan en este tick
 * | Política  | Cola (scheduler)     | Preempción canal (`app.c`) | Quantum/paso      |
 * |-----------|----------------------|----------------------------|-------------------|
 * | FIFO      | FCFS                 | No                         | N/A               |
 * | PRIORITY  | Mayor prioridad      | `app_priority_preempt_*`   | N/A               |
 * | SJF       | Trabajo más corto    | No                         | N/A               |
 * | SRTN      | Restante menor       | `app_srtn_preempt_*`       | N/A               |
 * | EDF       | Deadline + admisión U| `app_edf_preempt_*`        | Miss log          |
 * | RR        | Round-robin cola     | No (usa quantum en paso)  | `app_after_*`     |
 *
 * @par RR — particularidad
 * Tras `app_step_active_ships`, **no** se repite preempción/admisión: un solo ciclo
 * de despacho por tick (`rr_dispatched_this_tick`).
 *
 * @par Condición de terminación
 * Si `app_is_done()`, retorna sin consumir tick (el caller debe dejar de invocar).
 */
void app_loop(void) {
    if (app_is_done()) {
        return;
    }

    rr_preempted_this_tick = 0;
    rr_dispatched_this_tick = 0;

#if !defined(ARDUINO)
    os_logf("TICK: %d", tick);
#endif

#if defined(ARDUINO)
    if (__atomic_load_n(&g_intrusion_active, __ATOMIC_RELAXED)) {
        app_handle_intrusion_pause();
        return;
    }
#endif

    /*
     * ========================================================================
     *  FASE 1 — Sección crítica global (colas + canal + admisión)
     * ========================================================================
     */
    os_sync_lock();

    process_arrivals(tick);
    app_apply_priority_preemption();
    app_apply_srtn_preemption();
    app_apply_edf_preemption();
    app_admit_ships_to_canal();

    os_sync_unlock();

    /*
     * ========================================================================
     *  FASE 2 — Ejecución paralela controlada (hilos de barco)
     *  Sin os_sync_lock: evita deadlock con ship_task
     * ========================================================================
     */
    app_step_active_ships();

#if defined(ARDUINO)
    // If intrusion became active during ship stepping, suspend immediately
    // after the safe point (all steps ACKed).
    if (__atomic_load_n(&g_intrusion_active, __ATOMIC_RELAXED)) {
        app_handle_intrusion_pause();
        return;
    }
#endif

    /*
     * ========================================================================
     *  FASE 3 — Post-ejecución bajo lock (cleanup + segunda admisión)
     * ========================================================================
     */
    os_sync_lock();

    app_check_deadline_misses();
    app_cleanup_finished_ships();

    /* Tras mover barcos, puede haber huecos: repetir preempt/admit excepto RR. */
    if (ship_scheduler_get_policy() != SHIP_SCHED_RR) {
        app_apply_priority_preemption();
        app_apply_srtn_preemption();
        app_apply_edf_preemption();
        app_admit_ships_to_canal();
    }

    os_sync_unlock();

    /* I/O: mutex global + mutex por celda (ver app_update_outputs). */
    app_update_outputs();

    app_wait_or_yield(tick_delay_ms);

    tick++;
}


/**
 * @brief **[RTO]** Verdadero si el barco es patrulla (`priority == SHIP_PATROL_PRIORITY`).
 *
 * @param pcb PCB a clasificar.
 * @return 1 si es patrulla, 0 si no o `pcb == NULL`.
 */
static int app_is_patrol(
    const ship_thread_t* pcb
) {
    return pcb != 0 &&
           pcb->ship.priority == SHIP_PATROL_PRIORITY;
}

/**
 * @brief Devuelve el sentido opuesto del canal para reglas de patrulla.
 *
 * @param dir `DIR_LEFT_TO_RIGHT`, `DIR_RIGHT_TO_LEFT` u otro.
 * @return Sentido opuesto, o `FLOW_DIR_NONE` si `dir` no es válido.
 */
static int app_opposite_direction(
    int dir
) {
    if (dir == DIR_LEFT_TO_RIGHT) {
        return DIR_RIGHT_TO_LEFT;
    }

    if (dir == DIR_RIGHT_TO_LEFT) {
        return DIR_LEFT_TO_RIGHT;
    }

    return FLOW_DIR_NONE;
}

/**
 * @brief **[RTO]** Sentido de la patrulla actualmente dentro del canal, si existe.
 *
 * @details Usado para restringir admisión cuando una patrulla domina el tráfico.
 *
 * @return `DIR_*` de la patrulla activa, o `FLOW_DIR_NONE` si no hay patrulla dentro.
 */
static int app_active_patrol_direction(void) {
    int n = canal_active_count(&canal);

    for (int i = 0; i < n; i++) {
        ship_thread_t* pcb = canal_active_at(&canal, i);

        if (app_is_patrol(pcb)) {
            return pcb->ship.direction;
        }
    }

    return FLOW_DIR_NONE;
}

/**
 * @brief Indica si la simulación puede finalizar.
 *
 * @details
 * Condiciones **simultáneas** para cada barco configurado:
 * 1. Ya fue sometido (`submitted[i]`), es decir, pasó su tick de arribo.
 * 2. `thread.state == UL_THREAD_DONE` y `ship.state == STATE_DONE`.
 *
 * Si algún barco aún no llegó (`!submitted[i]`), retorna 0 aunque los demás terminaron.
 *
 * @return 1 si no quedan trabajos pendientes; 0 en caso contrario.
 */
int app_is_done(void) {
    if (ship_thread_count <= 0) {
        return 1;
    }

    for (int i = 0; i < ship_thread_count; i++) {
        /*
         * Si todavía no ha llegado su tick de arrival,
         * la simulación NO puede terminar.
         */
        if (!submitted[i]) {
            return 0;
        }

        /*
         * Si llegó, pero no ha terminado, la simulación NO puede terminar.
         */
        if (ship_threads[i].thread.state != UL_THREAD_DONE &&
            ship_threads[i].ship.state != STATE_DONE) {

            return 0;
        }
    }

    return 1;
}