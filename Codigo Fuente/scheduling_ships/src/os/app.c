#include "app.h"
#include "pcb.h"
#include "canal.h"
#include "app_config.h"
#include "os_log.h"
#include "oled_canal.h"
#include "os_sync.h"
#include "../platform/interface.h"

// NUEVAS IMPORTACIONES
// ULT
#include <ul_thread_backend.h>

// Nuevas del OS
#include "os/ship_dispatcher.h"
#include "os/ship_scheduler.h"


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
static pcb_t pcbs[APP_MAX_TOTAL_SHIPS];
static unsigned char submitted[APP_MAX_TOTAL_SHIPS];
static int pcb_count = 0;
static int tick = 0;
static int tick_delay_ms = 1000;

#if defined(ARDUINO)
static TaskHandle_t display_task_handle = 0;
static TaskHandle_t sensor_task_handle = 0;
#endif

static void app_update_outputs(void);
static void create_ship(pcb_t* pcb);
static void cleanup_finished_ship(pcb_t* pcb);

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

static void submit_or_log(pcb_t* pcb, int now_ticks) {
    if (pcb == 0) return;

    if (!ship_scheduler_submit(pcb, now_ticks, canal.current)) {
        os_logf("APP: tarea rechazada (barco=%d)", pcb->ship.id);
    }
}

static void process_arrivals(int tick) {
    for (int i = 0; i < pcb_count; i++) {
        if (submitted[i]) continue;
        if (pcbs[i].arrival_time != tick) continue;

        os_logf("APP: arribo del barco %d", pcbs[i].ship.id);
        submit_or_log(&pcbs[i], tick);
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

        int deadline = (sc->deadline_ticks > 0) ? sc->deadline_ticks : 1;
        pcbs[created] = pcb_create(&ship, sc->arrival_time_ticks, deadline);

        if (sc->wcet_ticks > 0) {
            pcbs[created].wcet_ticks = sc->wcet_ticks;
        }
        if (sc->period_ticks > 0) {
            pcbs[created].period_ticks = sc->period_ticks;
        }

        ship_print(&pcbs[created].ship);

        // Punto 1 del refactor: crear la vTask del barco (si aplica).
        create_ship(&pcbs[created]);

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
static void create_ship(pcb_t* pcb) {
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



static void cleanup_finished_ship(pcb_t* pcb) {
    if (pcb == 0) return;

#if defined(ARDUINO)
    if (pcb->thread.backend_handle != 0) {
        ul_thread_backend_delete(&pcb->thread);
        pcb->task_handle = 0;
    }
#endif
}


static void app_update_outputs(void) {
    pcb_t snapshot;
    int has_snapshot = 0;
    int canal_len = 0;
    pcb_t* current = 0;

    // Orden global de locks para evitar deadlocks:
    // 1) os_sync (matriz de estados)
    // 2) mutex por celda del canal
    os_sync_lock();
    ship_scheduler_update_leds();
    canal_len = canal.length;
    current = canal.current;

    // Snapshot consistente: congela el canal (todas las posiciones) y copia el PCB actual.
    canal_lock_all_cells(&canal);
    if (current != 0 && canal.current == current) {
        snapshot = *current;
        has_snapshot = 1;
    } else if (canal.current != 0) {
        snapshot = *canal.current;
        has_snapshot = 1;
    }
    canal_unlock_all_cells(&canal);
    os_sync_unlock();

    oled_canal_update_snapshot(canal_len, has_snapshot ? &snapshot : 0);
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
    pcb_t* saved_current = 0;

    // Snapshot de PCBs (posición y estado) para restauración exacta.
    int saved_pcb_pos[APP_MAX_TOTAL_SHIPS];
    ship_state_t saved_pcb_state[APP_MAX_TOTAL_SHIPS];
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

    saved_occupied = canal.occupied;
    saved_current = canal.current;
    saved_flow = canal.flow;

    for (int i = 0; i < pcb_count; i++) {
        saved_pcb_pos[i] = pcbs[i].canal_pos;
        saved_pcb_state[i] = pcbs[i].state;
        saved_pcb_quantum[i] = pcbs[i].quantum;
    }

    // Sacar todos los barcos del canal (vaciar celdas y resetear posiciones).
    for (int i = 0; i < saved_len; i++) {
        canal.cells[i] = -1;
    }
    for (int i = 0; i < pcb_count; i++) {
        if (pcbs[i].canal_pos >= 0) {
            pcbs[i].canal_pos = -1;
        }
    }
    canal.occupied = 0;
    canal.current = 0;
    flow_control_init(&canal.flow, saved_flow.policy);

    os_log("SENSOR: interrupción activada (placeholder) — canal evacuado");

    // Atender interrupción (placeholder).
    // Mantiene el sistema congelado por requerimiento.
    vTaskDelay(pdMS_TO_TICKS(APP_SENSOR_PLACEHOLDER_SERVICE_MS));

    // Restaurar canal y PCBs exactamente como estaban.
    for (int i = 0; i < (int)(sizeof(canal.cells) / sizeof(canal.cells[0])); i++) {
        canal.cells[i] = saved_cells[i];
    }
    for (int i = 0; i < pcb_count; i++) {
        pcbs[i].canal_pos = saved_pcb_pos[i];
        pcbs[i].state = saved_pcb_state[i];
        pcbs[i].ship.state = saved_pcb_state[i];
        pcbs[i].quantum = saved_pcb_quantum[i];
    }

    canal.occupied = saved_occupied;
    canal.current = saved_current;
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

    pcb_count = build_from_config(&cfg);
    os_logf("APP: barcos configurados=%d", pcb_count);

    process_arrivals(0);

    app_update_outputs();

#if defined(ARDUINO)
    if (display_task_handle == 0) {
        xTaskCreate(app_display_task, "oled_leds", 4096, 0, 1, &display_task_handle);
    }

    // Punto 8: sensor placeholder en un hilo dedicado (prioridad mayor).
    if (sensor_task_handle == 0) {
        xTaskCreate(app_sensor_task, "sensor", 4096, 0, 2, &sensor_task_handle);
    }
#endif
}

void app_loop() {
    pcb_t* running_snapshot = 0;

    os_sync_lock();

    // SIMULACIÓN DE ARRIBOS
    process_arrivals(tick);

    // Preempción por política (PRIORITY / SRTN / EDF)
    if (!canal_is_free(&canal) && canal.current != 0) {
        scheduler_preempt_reason_t reason =
        ship_scheduler_check_preemption(
            &canal.flow,
            tick,
            canal.current
        );
        if (reason != SCHED_PREEMPT_NONE) {
            os_logf("APP: preempción (%s)", scheduler_preempt_reason_to_str_es(reason));
            ship_dispatcher_dispatch_to_canal(&canal, scheduler_select_next());
        }
    }

    // CASO 2: canal libre -> despachar
    if (canal_is_free(&canal)) {
        ship_dispatcher_dispatch_to_canal(&canal, scheduler_select_next());
    }

    // Snapshot del que está RUNNING para despertarlo fuera del mutex.
    running_snapshot = canal.current;

    os_sync_unlock();

    // Punto 3+4 del refactor: el calendarizador despierta al RUNNING,
    // y la vTask del barco avanza su propia posición.
#if defined(ARDUINO)
    // Velocidad (speed): divide el tick en sub-intervalos tick/speed.
    // En cada sub-intervalo se hace wake 1 vez para avanzar 1 posición.
    int speed = 1;
    if (running_snapshot != 0 && running_snapshot->ship.speed > 0) {
        speed = running_snapshot->ship.speed;
    }

    // Si speed es muy grande, tick/speed puede ser < 1ms; limitamos para evitar busy loops.
    if (tick_delay_ms > 0 && speed > tick_delay_ms) {
        speed = tick_delay_ms;
    }

    if (tick_delay_ms <= 0) {
        // Sin timing definido: al menos una oportunidad de avance.
        ship_scheduler_wake_running(running_snapshot);
        taskYIELD();
    } else if (running_snapshot == 0) {
        // No hay RUNNING: consume el tick completo.
        vTaskDelay(pdMS_TO_TICKS(tick_delay_ms));
    } else {
        int base_ms = tick_delay_ms / speed;
        int rem_ms = tick_delay_ms % speed;

        for (int i = 0; i < speed; i++) {
            // Si se bloqueó en el intento anterior, no seguir despertándolo en este tick.
            if (i > 0) {
                os_sync_lock();
                int last_r = running_snapshot->last_move_result;
                os_sync_unlock();
                if (last_r == 0) {
                    break;
                }
            }

            ship_scheduler_wake_running(running_snapshot);

            // Espera hasta el siguiente sub-intervalo (excepto el último).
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

    // avanzar tiempo (1 tick) / finalizar si corresponde
    pcb_t* finished = canal_update(&canal);
    if (finished != 0 && finished->state == STATE_DONE) {
        os_logf("APP: barco %d finalizado (cleanup)", finished->ship.id);
        cleanup_finished_ship(finished);
    }

    // Punto 5: si el RUNNING está bloqueado, forzar cambio de contexto.
    // Esto evita que un barco rápido bloqueado monopolice CPU (p.ej. en PRIORITY).
    if (!canal_is_free(&canal) && canal.current != 0 && canal.current == running_snapshot) {
        if (running_snapshot->last_move_result == 0 && running_snapshot->remaining_time > 0) {
            ship_dispatcher_dispatch_to_canal(
            &canal,
            ship_scheduler_select_next(&canal.flow, tick)
        );
                }
    }

    // RR: consumir quantum exactamente 1 vez por tick y hacer context switch al expirar
    if (running_snapshot != 0 && running_snapshot->state == STATE_RUNNING) {
        scheduler_preempt_reason_t reason =
            ship_scheduler_tick(running_snapshot);
        if (reason != SCHED_PREEMPT_NONE) {
            os_logf("APP: preempción (%s)", scheduler_preempt_reason_to_str_es(reason));
            // Solo aplica si sigue siendo el actual.
            if (!canal_is_free(&canal) && canal.current == running_snapshot) {
                ship_dispatcher_dispatch_to_canal(&canal, scheduler_select_next());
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