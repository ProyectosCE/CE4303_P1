#include "scheduler.h"

#include "os_log.h"
#include "queue.h"
#include "leds_cola.h"

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

/**
 * @file scheduler.c
 * @brief Implementación del scheduler y sus políticas.
 *
 * @details
 * Implementa colas por dirección y distintos criterios de selección.
 *
 * - FIFO/FCFS: alterna entre colas izquierda/derecha para evitar inanición.
 * - PRIORITY: selecciona mayor prioridad.
 * - SJF: selecciona menor tiempo total estimado.
 * - SRTN: preemptivo; preempta si llega uno con menor tiempo restante.
 * - EDF: preemptivo; preempta si llega uno con deadline absoluto menor.
 *        Incluye control de admisión U = Σ(C/T) <= 1.
 * - RR: FIFO + quantum configurable; preempta al agotar quantum.
 *
 * Importante:
 * - El módulo no ejecuta el cambio de contexto; solo decide.
 * - `scheduler_tick()` centraliza el decremento de quantum para evitar bugs
 *   por decrementos duplicados en distintas capas.
 */

// Colas por dirección
static queue_t queue_left;
static queue_t queue_right;

// Política y configuración actual
static sched_policy_t current_policy;
static scheduler_config_t current_config;

// Para FIFO alternado
static int last_direction = -1;

typedef int (*pcb_better_fn)(const pcb_t* a, const pcb_t* b);

/**
 * @brief Comparador: verdadero si `a` es mejor que `b` por prioridad.
 */

static int is_better_priority(const pcb_t* a, const pcb_t* b) {
    return a->ship.priority > b->ship.priority;
}

/**
 * @brief Comparador: verdadero si `a` es mejor que `b` por tiempo restante.
 *
 * @details
 * Se usa tanto en SJF (selección no preemptiva) como en SRTN (preemptiva).
 */
static int is_better_remaining_time(const pcb_t* a, const pcb_t* b) {
    return a->remaining_time < b->remaining_time;
}

/**
 * @brief Comparador: verdadero si `a` tiene deadline absoluto menor que `b`.
 */
static int is_better_abs_deadline(const pcb_t* a, const pcb_t* b) {
    return a->abs_deadline < b->abs_deadline;
}

/**
 * @brief Busca el mejor elemento dentro de una cola circular sin removerlo.
 *
 * @details
 * Recorre los elementos efectivos (size) y aplica un comparador.
 * Complejidad: O(n).
 */
static pcb_t* queue_peek_best_by(queue_t* q, pcb_better_fn better) {
    if (q == 0 || q->size == 0) return 0;

    pcb_t* best = 0;
    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % MAX_SHIPS;
        pcb_t* p = q->data[idx];

        if (best == 0 || better(p, best)) {
            best = p;
        }
    }

    return best;
}

/**
 * @brief Obtiene el mejor PCB global considerando ambas direcciones.
 */
static pcb_t* peek_best_global(pcb_better_fn better) {
    pcb_t* best_left = queue_peek_best_by(&queue_left, better);
    pcb_t* best_right = queue_peek_best_by(&queue_right, better);

    if (best_left == 0) return best_right;
    if (best_right == 0) return best_left;

    return better(best_left, best_right) ? best_left : best_right;
}

/**
 * @brief Remueve un item específico de una cola circular.
 *
 * @details
 * Para políticas que requieren "mejor de toda la cola" (no solo front),
 * se elimina el elemento seleccionado compactando el arreglo.
 */
static int queue_remove_item(queue_t* q, pcb_t* item) {
    if (q == 0 || item == 0 || q->size == 0) return 0;

    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % MAX_SHIPS;
        if (q->data[idx] != item) continue;

        // Compactación: desplaza elementos posteriores una posición hacia adelante.
        for (int j = i; j < q->size - 1; j++) {
            int curr = (q->front + j) % MAX_SHIPS;
            int next = (q->front + j + 1) % MAX_SHIPS;
            q->data[curr] = q->data[next];
        }

        q->rear = (q->rear - 1 + MAX_SHIPS) % MAX_SHIPS;
        q->size--;
        return 1;
    }

    return 0;
}

/**
 * @brief Selecciona y remueve el mejor PCB global según el comparador.
 */
static pcb_t* select_best_global(pcb_better_fn better) {
    pcb_t* best = peek_best_global(better);
    if (best == 0) return 0;

    queue_t* q = (best->ship.direction == DIR_LEFT) ? &queue_left : &queue_right;
    (void)queue_remove_item(q, best);
    return best;
}

// Admission test helpers (EDF)
#define EDF_UTIL_SCALE_PPM 1000000u

/**
 * @brief Retorna el WCET (C) en ticks para EDF.
 *
 * @details
 * Si el PCB no trae un WCET explícito, se usa el tiempo del barco como
 * aproximación.
 */

static int pcb_wcet_ticks(const pcb_t* pcb) {
    if (pcb == 0) return 0;
    return (pcb->wcet_ticks > 0) ? pcb->wcet_ticks : pcb->ship.remaining_time;
}

/**
 * @brief Retorna el período (T) en ticks para EDF.
 *
 * @details
 * Si no se define, se usa `deadline` como aproximación (caso común D=T).
 */
static int pcb_period_ticks(const pcb_t* pcb) {
    if (pcb == 0) return 0;
    if (pcb->period_ticks > 0) return pcb->period_ticks;
    return pcb->deadline;
}

/**
 * @brief Calcula un término de utilización C/T escalado a PPM (partes por millón).
 *
 * @details
 * Se usa aritmética entera (sin float) para facilitar compatibilidad embebida.
 * Se redondea hacia arriba para ser conservador.
 */
static unsigned int edf_util_term_ppm(int wcet, int period) {
    if (wcet <= 0) return 0;
    if (period <= 0) return EDF_UTIL_SCALE_PPM + 1u;

    unsigned long long num = (unsigned long long)wcet * (unsigned long long)EDF_UTIL_SCALE_PPM;
    return (unsigned int)((num + (unsigned long long)period - 1ull) / (unsigned long long)period);
}

/**
 * @brief Utilización total U (PPM) de running + colas + extra (candidato).
 *
 * @details
 * EDF con control de admisión: si U > 1 (PPM), se rechaza la nueva tarea.
 */
static unsigned int edf_total_util_ppm(pcb_t* running, pcb_t* extra) {
    unsigned long long total = 0;

    if (running != 0 && running->state == STATE_RUNNING) {
        total += edf_util_term_ppm(pcb_wcet_ticks(running), pcb_period_ticks(running));
    }

    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % MAX_SHIPS;
        pcb_t* p = queue_left.data[idx];
        total += edf_util_term_ppm(pcb_wcet_ticks(p), pcb_period_ticks(p));
    }

    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % MAX_SHIPS;
        pcb_t* p = queue_right.data[idx];
        total += edf_util_term_ppm(pcb_wcet_ticks(p), pcb_period_ticks(p));
    }

    if (extra != 0) {
        total += edf_util_term_ppm(pcb_wcet_ticks(extra), pcb_period_ticks(extra));
    }

    if (total > 0xffffffffull) return 0xffffffffu;
    return (unsigned int)total;
}

/**
 * @brief Obtiene el quantum efectivo de RR (con fallback a default).
 */
static int rr_quantum_ticks(void) {
    return (current_config.rr_quantum_ticks > 0)
        ? current_config.rr_quantum_ticks
        : SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;
}

// FIFO
static pcb_t* peek_fifo(void) {

    int left_empty = queue_is_empty(&queue_left);
    int right_empty = queue_is_empty(&queue_right);

    if (left_empty && right_empty) return 0;

    if (!left_empty && !right_empty) {
        if (last_direction == DIR_LEFT) return queue_peek(&queue_right);
        return queue_peek(&queue_left);
    }

    if (!left_empty) return queue_peek(&queue_left);
    return queue_peek(&queue_right);
}

static pcb_t* select_fifo(void) {

    int left_empty = queue_is_empty(&queue_left);
    int right_empty = queue_is_empty(&queue_right);

    if (left_empty && right_empty) return 0;

    if (!left_empty && !right_empty) {
        if (last_direction == DIR_LEFT) {
            last_direction = DIR_RIGHT;
            return queue_dequeue(&queue_right);
        }
        last_direction = DIR_LEFT;
        return queue_dequeue(&queue_left);
    }

    if (!left_empty) {
        last_direction = DIR_LEFT;
        return queue_dequeue(&queue_left);
    }

    last_direction = DIR_RIGHT;
    return queue_dequeue(&queue_right);
}

// PUBLIC API
void scheduler_init(sched_policy_t policy, const scheduler_config_t* config) {
    queue_init(&queue_left);
    queue_init(&queue_right);

    leds_cola_init();

    current_policy = policy;

    current_config.rr_quantum_ticks = SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;
    if (config != 0) {
        current_config = *config;
        if (current_config.rr_quantum_ticks <= 0) {
            current_config.rr_quantum_ticks = SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;
        }
    }
}

sched_policy_t scheduler_get_policy(void) {
    return current_policy;
}

void scheduler_add(pcb_t* pcb) {
    if (pcb == 0) return;

    // Un proceso DONE no debe volver a calendarizarse.
    if (pcb->state == STATE_DONE) return;

    // El scheduler mantiene los listos en READY.
    pcb->state = STATE_READY;
    pcb->ship.state = pcb->state;

    queue_t* target = (pcb->ship.direction == DIR_LEFT) ? &queue_left : &queue_right;
    int enqueued = queue_enqueue(target, pcb);
    if (!enqueued) {
        os_logf("SCHED: cola llena, no se pudo encolar el barco %d", pcb->ship.id);
    }

}

int scheduler_submit(pcb_t* pcb, int now_ticks, pcb_t* running) {

    if (pcb == 0) return 0;

    // Release: fija el tiempo de llegada efectivo al sistema.
    pcb->arrival_time = now_ticks;

    if (pcb->wcet_ticks <= 0) {
        pcb->wcet_ticks = pcb->ship.remaining_time;
    }
    if (pcb->period_ticks <= 0) {
        pcb->period_ticks = pcb->deadline;
    }

    if (current_policy == SHIP_SCHED_EDF) {

        // Deadline absoluto: arrival + deadline relativo.
        pcb->abs_deadline = pcb->arrival_time + pcb->deadline;

        unsigned int util_ppm = edf_total_util_ppm(running, pcb);
        // Control de admisión (conservador): rechaza si U > 1.
        if (util_ppm > EDF_UTIL_SCALE_PPM) {
            os_logf(
                "EDF: tarea rechazada (barco=%d, U=%u/%u)",
                pcb->ship.id,
                util_ppm,
                EDF_UTIL_SCALE_PPM
            );
            return 0;
        }

        os_logf(
            "EDF: tarea aceptada (barco=%d, C=%d, T=%d, deadline_abs=%d)",
            pcb->ship.id,
            pcb_wcet_ticks(pcb),
            pcb_period_ticks(pcb),
            pcb->abs_deadline
        );
    }

    scheduler_add(pcb);
    return 1;
}

pcb_t* scheduler_peek_best(void) {
    switch (current_policy) {
        case SHIP_SCHED_FIFO:
            return peek_fifo();
        case SHIP_SCHED_PRIORITY:
            return peek_best_global(is_better_priority);
        case SHIP_SCHED_SJF:
            return peek_best_global(is_better_remaining_time);
        case SHIP_SCHED_SRTN:
            return peek_best_global(is_better_remaining_time);
        case SHIP_SCHED_EDF:
            return peek_best_global(is_better_abs_deadline);
        case SHIP_SCHED_RR:
            return peek_fifo();
        default:
            return 0;
    }
}

pcb_t* scheduler_select_next(void) {
    pcb_t* next = 0;
    switch (current_policy) {
        case SHIP_SCHED_FIFO:
            next = select_fifo();
            break;
        case SHIP_SCHED_PRIORITY:
            next = select_best_global(is_better_priority);
            break;
        case SHIP_SCHED_SJF:
            next = select_best_global(is_better_remaining_time);
            break;
        case SHIP_SCHED_SRTN:
            next = select_best_global(is_better_remaining_time);
            break;
        case SHIP_SCHED_EDF:
            next = select_best_global(is_better_abs_deadline);
            break;
        case SHIP_SCHED_RR:
            next = select_fifo();
            break;
        default:
            next = 0;
            break;
    }

    return next;
}

void scheduler_update_leds(void) {
    leds_cola_update_from_queues(&queue_left, &queue_right);
}

void scheduler_on_dispatch(pcb_t* pcb) {
    if (pcb == 0) return;

    if (current_policy == SHIP_SCHED_RR) {
        // Inicializa quantum al momento de entrar al CPU/canal.
        pcb->quantum = rr_quantum_ticks();
    } else {
        pcb->quantum = 0;
    }
}

scheduler_preempt_reason_t scheduler_check_preemption(pcb_t* running) {
    if (running == 0) return SCHED_PREEMPT_NONE;

    pcb_t* best = scheduler_peek_best();
    if (best == 0) return SCHED_PREEMPT_NONE;

    switch (current_policy) {
        case SHIP_SCHED_PRIORITY:
            return (best->ship.priority > running->ship.priority)
                ? SCHED_PREEMPT_PRIORITY
                : SCHED_PREEMPT_NONE;

        case SHIP_SCHED_SRTN:
            return (best->remaining_time < running->remaining_time)
                ? SCHED_PREEMPT_SRTN
                : SCHED_PREEMPT_NONE;

        case SHIP_SCHED_EDF:
            // EDF preemptivo: si existe alguien con deadline absoluto menor.
            return (best->abs_deadline < running->abs_deadline)
                ? SCHED_PREEMPT_EDF
                : SCHED_PREEMPT_NONE;

        case SHIP_SCHED_FIFO:
        case SHIP_SCHED_SJF:
        case SHIP_SCHED_RR:
        default:
            return SCHED_PREEMPT_NONE;
    }
}

scheduler_preempt_reason_t scheduler_tick(pcb_t* running) {
    if (running == 0) return SCHED_PREEMPT_NONE;

    if (current_policy == SHIP_SCHED_RR) {
        // Contabilidad de quantum: exactamente 1 decremento por tick.
        if (running->quantum > 0) {
            running->quantum--;
        }

        // Si llega a 0, el app/dispatcher debe hacer cambio de contexto.
        if (running->quantum == 0) {
            return SCHED_PREEMPT_RR_QUANTUM;
        }
    }

    return SCHED_PREEMPT_NONE;
}

#if defined(ARDUINO)
void scheduler_wake_running(pcb_t* running) {
    if (running == 0) return;
    if (running->state != STATE_RUNNING) return;
    if (running->task_handle == 0) return;

    // Notificación tipo "tick de CPU": ship_task ejecuta 1 paso y vuelve a dormir.
    xTaskNotifyGive(running->task_handle);
}
#endif

const char* scheduler_preempt_reason_to_str_es(scheduler_preempt_reason_t reason) {
    switch (reason) {
        case SCHED_PREEMPT_PRIORITY:
            return "prioridad";
        case SCHED_PREEMPT_SRTN:
            return "tiempo restante menor (SRTN)";
        case SCHED_PREEMPT_EDF:
            return "deadline más cercano (EDF)";
        case SCHED_PREEMPT_RR_QUANTUM:
            return "quantum agotado (RR)";
        case SCHED_PREEMPT_NONE:
        default:
            return "sin preempción";
    }
}
