#include "os/app.h"
#include "os/canal.h"
#include "os/app_config.h"
#include "os/os_log.h"
#include "os/os_sync.h"
#include "../platform/interface.h"

// NUEVAS IMPORTACIONES
// ULT
#include <ul_thread_backend.h>

// Nuevas del OS
#include "os/ship_dispatcher.h"
#include "os/ship_scheduler.h"
#include "os/ship_thread.h"
#include "os/flow_control.h"

// Importacion io
#include "io/leds_cola.h"
#include "io/oled_canal.h"

#include <stdio.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

/**
 * @file app.c
 * @brief Orquestación del sistema por ticks.
 *
 * @details
 * El módulo `app` conecta las piezas:
 * - Lee configuración efectiva (defaults + sanitización).
 * - Inicializa scheduler y canal.
 * - En cada tick:
 *   1) libera tareas cuyo arrival_time == tick
 *   2) consulta preempción según política (si aplica)
 *   3) despacha si el canal está libre
 *   4) avanza la ejecución del canal
 *   5) consume quantum RR (scheduler_tick)
 *
 * Importante: aquí no se codifican políticas ni parámetros; todo viene de app_config.
 */

static canal_t canal;
static ship_thread_t ship_threads[APP_MAX_TOTAL_SHIPS];
static unsigned char submitted[APP_MAX_TOTAL_SHIPS];
static int ship_thread_count = 0;
static int tick = 0;
static int tick_delay_ms = 1000;
static int finished_ship_count = 0;
static int rr_preempted_this_tick = 0;
static int rr_dispatched_this_tick = 0;



#if defined(ARDUINO)
static TaskHandle_t sensor_task_handle = 0;
#endif


static void app_update_outputs(void);
static void create_ship_task(ship_thread_t* pcb);
static void cleanup_finished_ship_task(ship_thread_t* pcb);
static void app_wait_or_yield(int ms);



//PROTOTIPOS HELPERS PATRULLAS
static int app_is_patrol(
    const ship_thread_t* pcb
);

static int app_opposite_direction(
    int dir
);

static int app_active_patrol_direction(void);

// FIN PROTOTIPOS HELPERS PATRULLAS

// HELPERS PRIORITY
static ship_thread_t* app_worst_active_by_priority(void);
static void app_after_successful_step(
    ship_thread_t* pcb
);
// FIN HELPERS PRIORITY



static int app_apply_priority_preemption(void);

static int app_priority_preempt_once(void);

static int app_dispatch_target_pos(
    const ship_thread_t* pcb
);

static ship_thread_t* app_active_at_position(
    int pos
);

static int app_apply_srtn_preemption(void);
static int app_srtn_preempt_once(void);
static ship_thread_t* app_worst_active_by_srtn(void);

static int app_apply_edf_preemption(void);
static int app_edf_preempt_once(void);
static ship_thread_t* app_worst_active_by_edf(void);

static int app_apply_edf_preemption(void);

//CONTROL DE FLUJO NUEVO
static int app_admit_ships_to_canal(void);

static int app_snapshot_active_ships(
    ship_thread_t** out,
    int max_out
);

static void app_step_active_ships(void);
static void app_cleanup_finished_ships(void);
// FIN CONTROL FLUJO NUEVO

#if defined(ARDUINO)
static void app_sensor_task(void* arg);
static void app_handle_sensor_interrupt_placeholder(void);
#endif

#if defined(ARDUINO)
// Placeholder: período para simular activación del sensor.
// En el futuro, este task debería ser notificado por una ISR real.
#ifndef APP_SENSOR_PLACEHOLDER_PERIOD_MS
#define APP_SENSOR_PLACEHOLDER_PERIOD_MS 5000
#endif

// Tiempo de "atención" de interrupción placeholder (mantener pequeño).
#ifndef APP_SENSOR_PLACEHOLDER_SERVICE_MS
#define APP_SENSOR_PLACEHOLDER_SERVICE_MS 50
#endif
#endif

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

static int build_from_config(const app_config_t* cfg) {
    if (cfg == 0) return 0;

    // Se enforcea el máximo por dirección para cumplir el requerimiento del curso.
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

// crear un barco en un vtask
/*
1. **Creación del barco**
   - El primer paso del refactor es definir y crear la entidad barco (estructura y lógica base).
2. **Cada barco como vTask**
   - Refactorizar la implementación para que cada barco sea representado por un hilo (vTask) independiente. Inicialmente dormido.

3. **Control de ejecución de barcos (wake/sleep)**
   - El calendarizador debe decidir cuándo cada barco (vTask) se "despierta" (wake) o "duerme" (sleep), simulando el control de CPU, ya que no se puede manipular el calendarizador del sistema operativo subyacente.

4. **Avance de barcos**
   - Cada hilo/barco debe ejecutar la lógica para avanzar su posición en el canal de forma autónoma.
*/
static void create_ship_task(ship_thread_t* pcb) {
    if (pcb == 0) return;
    if (pcb->thread.backend_handle != 0) return;

    pcb->canal_ctx = (void*)&canal;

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



static void cleanup_finished_ship_task(ship_thread_t* pcb) {
    if (pcb == 0) return;

    if (pcb->thread.backend_handle != 0) {
        ul_thread_backend_delete(&pcb->thread);
    }
}


static void app_update_outputs(void) {
    oled_canal_snapshot_list_t list;
    int canal_len = 0;

    list.count = 0;

    os_sync_lock();

    ship_scheduler_update_leds();

    canal_len = canal.length;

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

    os_sync_unlock();

    oled_canal_publish_snapshot_list(
        canal_len,
        &list
    );
}


#if defined(ARDUINO)
static void app_handle_sensor_interrupt_placeholder(void) {
    // Atiende inmediatamente: este task corre con mayor prioridad.
    // Requerimiento: guardar estado del canal, sacar todos los barcos,
    // atender interrupción, devolver barcos.

    // Snapshot del canal (solo datos, no mutex handles).
    int saved_len = 0;
    int saved_cells[128];
    int saved_occupied = 0;
    flow_control_t saved_flow;
    ship_thread_t* saved_current = 0;

    // Snapshot de PCBs (posición y estado) para restauración exacta.
    int saved_pcb_pos[APP_MAX_TOTAL_SHIPS];
    ul_thread_state_t saved_thread_state[APP_MAX_TOTAL_SHIPS];
    ship_state_t saved_ship_state[APP_MAX_TOTAL_SHIPS];
    int saved_pcb_quantum[APP_MAX_TOTAL_SHIPS];

    // Bloquea matriz de estados y el canal completo para congelar el sistema.
    os_sync_lock();
    canal_lock_all_cells(&canal);

    saved_len = canal.length;
    if (saved_len < 0) saved_len = 0;
    if (saved_len > (int)(sizeof(saved_cells) / sizeof(saved_cells[0]))) {
        saved_len = (int)(sizeof(saved_cells) / sizeof(saved_cells[0]));
    }

    for (int i = 0; i < (int)(sizeof(saved_cells) / sizeof(saved_cells[0])); i++) {
        saved_cells[i] = canal.cells[i];
    }

    saved_occupied = canal.has_running;
    saved_current = canal.running;
    saved_flow = canal.flow;

    for (int i = 0; i < ship_thread_count; i++) {
        saved_pcb_pos[i] = ship_threads[i].canal_pos;
        saved_thread_state[i] = ship_threads[i].thread.state;
        saved_ship_state[i] = ship_threads[i].ship.state;
        saved_pcb_quantum[i] = ship_threads[i].thread.quantum;
    }

    // Sacar todos los barcos del canal (vaciar celdas y resetear posiciones).
    for (int i = 0; i < saved_len; i++) {
        canal.cells[i] = -1;
    }
    for (int i = 0; i < ship_thread_count; i++) {
        if (ship_threads[i].canal_pos >= 0) {
            ship_threads[i].canal_pos = -1;
        }
    }
    canal.has_running = 0;
    canal.running = 0;
    flow_control_init(&canal.flow, saved_flow.policy);

    os_log("SENSOR: interrupción activada (placeholder) — canal evacuado");

    // Atender interrupción (placeholder).
    // Mantiene el sistema congelado por requerimiento.
    vTaskDelay(pdMS_TO_TICKS(APP_SENSOR_PLACEHOLDER_SERVICE_MS));

    // Restaurar canal y PCBs exactamente como estaban.
    for (int i = 0; i < (int)(sizeof(canal.cells) / sizeof(canal.cells[0])); i++) {
        canal.cells[i] = saved_cells[i];
    }
    for (int i = 0; i < ship_thread_count; i++) {
        ship_threads[i].canal_pos = saved_pcb_pos[i];
      
        ship_threads[i].thread.state = saved_thread_state[i];
        ship_threads[i].ship.state = saved_ship_state[i];
        ship_threads[i].thread.quantum = saved_pcb_quantum[i];
    }

    canal.has_running = saved_occupied;
    canal.running = saved_current;
    canal.flow = saved_flow;

    os_log("SENSOR: interrupción atendida (placeholder) — canal restaurado");

    canal_unlock_all_cells(&canal);
    os_sync_unlock();
}

static void app_sensor_task(void* arg) {
    (void)arg;

    for (;;) {
        // Placeholder: se activa por timeout. En el futuro: notificación desde ISR.
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(APP_SENSOR_PLACEHOLDER_PERIOD_MS));
        app_handle_sensor_interrupt_placeholder();
    }
}
#endif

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
        if (sensor_task_handle == 0) {
            os_log("APP: sensor task creation disabled for debug");
            /* xTaskCreate(app_sensor_task, "sensor", 4096, 0, 2, &sensor_task_handle); */
        }
    #endif
}

static void app_wait_or_yield(int ms) {
    if (ms > 0) {
        platform_delay_ms(ms);
    } else {
        ul_thread_backend_yield();
    }
}


static int app_admit_ships_to_canal(void) {
    int admitted = 0;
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

void app_loop(void) {
    if (app_is_done()) {
        return;
    }

    rr_preempted_this_tick = 0;
    rr_dispatched_this_tick = 0;

#if !defined(ARDUINO)
    os_logf("TICK: %d", tick);
#endif

    os_sync_lock();

    process_arrivals(tick);
    app_apply_priority_preemption();
    app_apply_srtn_preemption();
    app_apply_edf_preemption();
    app_admit_ships_to_canal();

    os_sync_unlock();

    app_step_active_ships();

    os_sync_lock();

    app_check_deadline_misses();
    app_cleanup_finished_ships();

    if (ship_scheduler_get_policy() != SHIP_SCHED_RR) {
        app_apply_priority_preemption();
        app_apply_srtn_preemption();
        app_apply_edf_preemption();
        app_admit_ships_to_canal();
    }

    os_sync_unlock();

    app_update_outputs();

    app_wait_or_yield(tick_delay_ms);

    tick++;
}


//FUNCIONES DE PATRULLAS
static int app_is_patrol(
    const ship_thread_t* pcb
) {
    return pcb != 0 &&
           pcb->ship.priority == SHIP_PATROL_PRIORITY;
}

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
// FIN FUNCIONES DE PATRULLAS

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