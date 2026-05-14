#include "os/app.h"
#include "os/canal.h"
#include "os/app_config.h"
#include "os/os_log.h"
#include "io/oled_canal.h"
#include "os/os_sync.h"
#include "../platform/interface.h"

// NUEVAS IMPORTACIONES
// ULT
#include <ul_thread_backend.h>

// Nuevas del OS
#include "os/ship_dispatcher.h"
#include "os/ship_scheduler.h"
#include "os/ship_thread.h"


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

#if defined(ARDUINO)
static TaskHandle_t sensor_task_handle = 0;
#endif


#if defined(ARDUINO)
static TaskHandle_t display_task_handle = 0;
static StaticTask_t display_task_tcb;

#ifndef APP_DISPLAY_TASK_STACK_BYTES
#define APP_DISPLAY_TASK_STACK_BYTES 8192
#endif

#define APP_DISPLAY_TASK_STACK_WORDS \
    ((APP_DISPLAY_TASK_STACK_BYTES + sizeof(StackType_t) - 1) / sizeof(StackType_t))

static StackType_t display_task_stack[APP_DISPLAY_TASK_STACK_WORDS];
#endif

static void app_update_outputs(void);
static void create_ship_task(ship_thread_t* pcb);
static void cleanup_finished_ship_task(ship_thread_t* pcb);

#if defined(ARDUINO)
static void app_display_task(void* arg);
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

static void submit_or_log(ship_thread_t* pcb, int now_ticks) {
    if (pcb == 0) return;

    if (!ship_scheduler_submit(pcb, now_ticks, canal.running)) {
        os_logf("APP: tarea rechazada (barco=%d)", pcb->ship.id);
    }
}

static void process_arrivals(int tick) {
    for (int i = 0; i < ship_thread_count; i++) {
        if (submitted[i]) continue;
        if (ship_threads[i].thread.arrival_time != tick) continue;

        os_logf("APP: arribo del barco %d", ship_threads[i].ship.id);
        submit_or_log(&ship_threads[i], tick);
        submitted[i] = 1;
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

        if (sc->direction == DIR_LEFT) {
            if (left_count >= APP_MAX_SHIPS_PER_DIR) {
                os_logf(
                    "APP: se ignora barco %d (máximo %d por IZQUIERDA)",
                    sc->id,
                    APP_MAX_SHIPS_PER_DIR
                );
                continue;
            }
            left_count++;
        } else if (sc->direction == DIR_RIGHT) {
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

        ship_threads[created] = ship_thread_create(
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
        //os_logf("ANTES create_ship_task");
        create_ship_task(&ship_threads[created]);
        //os_logf("DESPUES create_ship_task");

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
#if defined(ARDUINO)
    if (pcb == 0) return;
    if (pcb->task_handle != 0) return;

    pcb->canal_ctx = (void*)&canal;

    pcb->thread.entry = ship_task;
    pcb->thread.arg = (void*)pcb;
    pcb->thread.user_data = (void*)pcb;

    char task_name[16];
    (void)snprintf(task_name, sizeof(task_name), "ship_%d", pcb->ship.id);

    int ok = ul_thread_backend_create_static_pinned(
        &pcb->thread,
        task_name,
        SHIP_TASK_STACK_BYTES,
        1,
        pcb->core_id,
        pcb->task_stack,
        &pcb->task_tcb
    );

    if (!ok) {
        pcb->task_handle = 0;
        os_logf(
            "APP: no se pudo crear vTask estática para barco=%d",
            pcb->ship.id
        );
        return;
    }

    pcb->task_handle = (TaskHandle_t)pcb->thread.backend_handle;
#else
    (void)pcb;
#endif
}



static void cleanup_finished_ship_task(ship_thread_t* pcb) {
    if (pcb == 0) return;

#if defined(ARDUINO)
    if (pcb->thread.backend_handle != 0) {
        ul_thread_backend_delete(&pcb->thread);
        pcb->task_handle = 0;
    }
#endif
}


static void app_update_outputs(void) {
    oled_ship_snapshot_t snapshot;
    int has_snapshot = 0;
    int canal_len = 0;
    ship_thread_t* current = 0;

    os_sync_lock();

    ship_scheduler_update_leds();

    canal_len = canal.length;

    canal_lock_all_cells(&canal);

    current = canal.running;

    if (current != 0) {
        snapshot.id = current->ship.id;
        snapshot.direction = current->ship.direction;
        snapshot.priority = current->ship.priority;
        snapshot.speed = current->ship.speed;
        snapshot.canal_pos = current->canal_pos;
        snapshot.remaining_time = current->thread.remaining_time;
        snapshot.quantum = current->thread.quantum;
        snapshot.ship_state = current->ship.state;
        snapshot.thread_state = current->thread.state;

        has_snapshot = 1;
    }

    canal_unlock_all_cells(&canal);
    os_sync_unlock();

    oled_canal_update_snapshot(
        canal_len,
        has_snapshot ? &snapshot : 0
    );
}

#if defined(ARDUINO)
static void app_display_task(void* arg) {
    (void)arg;

    for (;;) {
        app_update_outputs();
        vTaskDelay(pdMS_TO_TICKS(tick_delay_ms));
    }
}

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
    app_config_t cfg;
    app_config_get_effective(&cfg);

    tick_delay_ms = (cfg.tick_delay_ms > 0) ? cfg.tick_delay_ms : 1000;

    os_sync_init();

    os_log("APP: inicializando (config + scheduler + canal)");
    os_logf("APP: modo de canal=%s", sched_policy_to_str(cfg.policy));

    int canal_len = (cfg.canal_length > 0) ? cfg.canal_length : 100;
    canal_init(&canal, canal_len);

    oled_canal_init(canal_len);

    ship_scheduler_init(cfg.policy, &cfg.scheduler);

    ship_thread_count = build_from_config(&cfg);
    os_logf("APP: barcos configurados=%d", ship_thread_count);

    process_arrivals(0);

    app_update_outputs();

#if defined(ARDUINO)
    #if defined(ARDUINO)
    if (display_task_handle == 0) {
            display_task_handle = xTaskCreateStaticPinnedToCore(
                app_display_task,
                "oled_leds",
                APP_DISPLAY_TASK_STACK_BYTES,
                0,
                1,
                display_task_stack,
                &display_task_tcb,
                1
            );

            if (display_task_handle == 0) {
                os_log("APP: no se pudo crear display task estática");
            }
        }
    #endif

    // Punto 8: sensor placeholder en un hilo dedicado (prioridad mayor).
    if (sensor_task_handle == 0) {
        os_log("APP: sensor task creation disabled for debug");
        /* xTaskCreate(app_sensor_task, "sensor", 4096, 0, 2, &sensor_task_handle); */
    }
#endif
}



void app_loop() {
    ship_thread_t* running_snapshot = 0;

    os_sync_lock();

    // 1. Procesar arribos del tick actual.
    process_arrivals(tick);

    // 2. Revisar preempción por política.
    if (!canal_is_free(&canal) && canal.running != 0) {
        scheduler_preempt_reason_t reason =
            ship_scheduler_check_preemption(
                &canal.flow,
                tick,
                canal.running
            );

        if (reason != SCHED_PREEMPT_NONE) {
            os_logf(
                "APP: preempción (%s)",
                scheduler_preempt_reason_to_str_es(reason)
            );

            ship_dispatcher_context_switch(&canal, tick);
        }
    }

    // 3. Si no hay barco ejecutando, seleccionar uno según flow_control.
    if (canal_is_free(&canal)) {
        ship_thread_t* next = ship_scheduler_select_next(&canal.flow, tick);
        ship_dispatcher_dispatch_to_canal(&canal, next);
    }

    // 4. Snapshot del RUNNING para despertarlo fuera del mutex global.
    running_snapshot = canal.running;

    os_sync_unlock();

#if defined(ARDUINO)
    int speed = 1;

    if (running_snapshot != 0 && running_snapshot->ship.speed > 0) {
        speed = running_snapshot->ship.speed;
    }

    if (tick_delay_ms > 0 && speed > tick_delay_ms) {
        speed = tick_delay_ms;
    }

    if (tick_delay_ms <= 0) {
        ship_scheduler_wake_running(running_snapshot);
        taskYIELD();
    } else if (running_snapshot == 0) {
        vTaskDelay(pdMS_TO_TICKS(tick_delay_ms));
    } else {
        int base_ms = tick_delay_ms / speed;
        int rem_ms = tick_delay_ms % speed;

        for (int i = 0; i < speed; i++) {
            if (i > 0) {
                os_sync_lock();
                int last_r = running_snapshot->last_move_result;
                os_sync_unlock();

                if (last_r == 0) {
                    break;
                }
            }

            ship_scheduler_wake_running(running_snapshot);

            if (i < speed - 1) {
                int slice_ms = base_ms + ((i < rem_ms) ? 1 : 0);

                if (slice_ms > 0) {
                    vTaskDelay(pdMS_TO_TICKS(slice_ms));
                } else {
                    taskYIELD();
                }
            }
        }
    }
#endif

    os_sync_lock();

    // 5. Actualizar canal y finalizar si corresponde.
    ship_thread_t* finished = canal_update(&canal);

    if (finished != 0 && finished->thread.state == UL_THREAD_DONE) {
        ship_dispatcher_on_finished(finished);

        os_logf(
            "APP: barco %d finalizado (cleanup)",
            finished->ship.id
        );

        cleanup_finished_ship_task(finished);
    }

    // 6. Si el RUNNING quedó bloqueado, hacer cambio de contexto.
    if (!canal_is_free(&canal) &&
        canal.running != 0 &&
        canal.running == running_snapshot) {

        if (running_snapshot->last_move_result == 0 &&
            running_snapshot->thread.remaining_time > 0) {

            ship_dispatcher_context_switch(&canal, tick);
        }
    }

    // 7. RR: consumir quantum una vez por tick.
    if (running_snapshot != 0 &&
        running_snapshot->thread.state == UL_THREAD_RUNNING) {

        scheduler_preempt_reason_t reason =
            ship_scheduler_tick(running_snapshot);

        if (reason != SCHED_PREEMPT_NONE) {
            os_logf(
                "APP: preempción (%s)",
                scheduler_preempt_reason_to_str_es(reason)
            );

            if (!canal_is_free(&canal) &&
                canal.running == running_snapshot) {

                ship_dispatcher_context_switch(&canal, tick);
            }
        }
    }

    os_sync_unlock();

#if !defined(ARDUINO)
    app_update_outputs();
#endif

    tick++;

#if !defined(ARDUINO)
    platform_delay_ms(tick_delay_ms);
#endif
}