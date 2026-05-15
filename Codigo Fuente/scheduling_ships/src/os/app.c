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

#if defined(ARDUINO)
// Ultrasonic intrusion state (set from platform task; read from app_loop)
static volatile int g_intrusion_active = 0;
static volatile int g_intrusion_evac_pending = 0;

extern void platform_ultrasonic_start(void);

static void app_handle_intrusion_pause(void);
static void app_evict_canal_and_requeue_all(void);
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

    // Expose current canal direction to the platform (ESP32/SIM).
    // This is read-only from OS state and does not affect scheduling logic.
    platform_set_canal_direction(canal_get_active_direction(&canal));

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

static void app_handle_intrusion_pause(void) {
    // Evacuate exactly once per activation.
    if (__atomic_load_n(&g_intrusion_evac_pending, __ATOMIC_RELAXED)) {
        app_evict_canal_and_requeue_all();
    }

    // Full suspension while active: no admissions, no moves, no tick advance.
    // Keep CPU usage low.
    platform_delay_ms(10);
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
        platform_ultrasonic_start();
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
                candidate
            );

            admitted++;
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
            candidate
        );

        /*
         * Entra una sola patrulla.
         * En ciclos posteriores, mientras esté activa,
         * se aplicará la regla de misma dirección.
         */
        return 1;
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
            candidate
        );

        admitted++;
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

void app_loop() {

    #if !defined(ARDUINO)
        os_logf("TICK: %d", tick);
    #endif


#if defined(ARDUINO)
    if (__atomic_load_n(&g_intrusion_active, __ATOMIC_RELAXED)) {
        app_handle_intrusion_pause();
        return;
    }
#endif

    os_sync_lock();

    /*
     * 1. Procesar arribos del tick actual.
     */
    process_arrivals(tick);

    /*
     * 2. Admitir barcos antes de mover.
     * Puede admitir más de uno si el modo de flujo lo permite
     * y la celda de entrada está libre.
     */
    app_admit_ships_to_canal();

    os_sync_unlock();

    /*
     * 3. Avanzar todos los barcos activos.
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

    os_sync_lock();

    /*
     * 4. Limpiar barcos que ya salieron del canal.
     */
    app_cleanup_finished_ships();

    /*
     * 5. Intentar admitir de nuevo.
     * Esto permite que si la entrada quedó libre después del avance,
     * pueda entrar otro barco en el mismo ciclo.
     */
    app_admit_ships_to_canal();

    os_sync_unlock();

    /*
     * 6. Actualizar salidas.
     */
    app_update_outputs();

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