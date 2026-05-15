/**
 * @file ship_scheduler.c
 * @brief Scheduler de barcos por política (FIFO/PRIO/SJF/SRTN/EDF/RR) y dirección.
 *
 * @details
 * Este módulo mantiene dos colas ULT independientes:
 * - `queue_left`: barcos que viajan IZQ->DER.
 * - `queue_right`: barcos que viajan DER->IZQ.
 *
 * Además encapsula:
 * - Selección del “mejor” candidato según la política de scheduling.
 * - Integración con `flow_control` para decidir dirección de admisión.
 * - Reglas especiales para patrullas (tiempo real / HARD-RTO): una patrulla
 *   tiene prioridad sobre el resto dentro de su dirección y usa criterio
 *   `is_better_patrol_rt()` basado en deadline absoluto.
 * - Actualización de LEDs de cola (snapshot) para IO.
 */

#include "os/ship_scheduler.h"

#include "os/os_log.h"
#include "io/leds_cola.h"

#include <ul_thread_scheduler.h>
#include <ul_thread_backend.h>
#include <ul_thread_queue.h>

/** @brief Prioridad numérica de patrulla (RTO / HARD). */
#define PATROL_PRIORITY 3

/** @brief Escala PPM para test de utilización EDF: U ≤ 1 ⇔ util_ppm ≤ 10⁶. */
#define EDF_UTIL_SCALE_PPM 1000000u

/** @brief Cola de barcos con sentido IZQ→DER (`DIR_LEFT_TO_RIGHT`). */
static ul_thread_queue_t queue_left;

/** @brief Cola de barcos con sentido DER→IZQ (`DIR_RIGHT_TO_LEFT`). */
static ul_thread_queue_t queue_right;

/** @brief Política de calendarización activa (FIFO, PRIO, SJF, …). */
static sched_policy_t current_policy;

/** @brief Parámetros derivados (p. ej. `rr_quantum_ticks`). */
static scheduler_config_t current_config;

/** @brief Motor ULT genérico para PRIORITY, EDF y RR. */
static ul_thread_scheduler_t g_ul_scheduler;

/**
 * @brief Tipo de función comparadora para elegir el “mejor” PCB en una cola.
 * @return No cero si @p a es estrictamente mejor que @p b.
 */
typedef int (*ship_thread_better_fn)(
    const ship_thread_t* a,
    const ship_thread_t* b
);

/**
 * @brief Mapea política del curso a política interna ULT.
 * @details SJF y SRTN usan comparadores locales (`is_better_sjf` / `is_better_srtn`).
 */
static ul_sched_policy_t to_ul_policy(sched_policy_t policy) {
    switch (policy) {
        case SHIP_SCHED_FIFO:
            return UL_SCHED_FIFO;

        case SHIP_SCHED_PRIORITY:
            return UL_SCHED_PRIORITY;

        case SHIP_SCHED_SJF:
            return UL_SCHED_SJF;

        case SHIP_SCHED_SRTN:
            return UL_SCHED_SRTN;

        case SHIP_SCHED_EDF:
            return UL_SCHED_EDF;

        case SHIP_SCHED_RR:
            return UL_SCHED_RR;

        default:
            return UL_SCHED_FIFO;
    }
}

static ship_thread_t* thread_to_ship_thread(ul_thread_t* thread) {
    if (thread == 0) return 0;
    return (ship_thread_t*)thread->user_data;
}

static const ship_thread_t* thread_to_const_ship_thread(
    const ul_thread_t* thread
) {
    if (thread == 0) return 0;
    return (const ship_thread_t*)thread->user_data;
}

static int pcb_is_patrol(const ship_thread_t* pcb) {
    return (pcb != 0 && pcb->ship.priority == PATROL_PRIORITY);
}



static int ceil_div_int(
    int a,
    int b
) {
    if (b <= 0) b = 1;
    if (a <= 0) return 0;

    return (a + b - 1) / b;
}

static int pcb_estimated_total_ticks(
    const ship_thread_t* pcb
) {
    if (pcb == 0) return 0;

    int distance = pcb->thread.service_time;

    if (distance <= 0) {
        distance = pcb->ship.remaining_time;
    }

    if (distance <= 0) {
        distance = 1;
    }

    int speed = pcb->ship.speed;

    if (speed <= 0) {
        speed = 1;
    }

    return (distance + speed - 1) / speed;
}

static int pcb_estimated_remaining_ticks(
    const ship_thread_t* pcb
) {
    if (pcb == 0) return 0;

    int distance = pcb->thread.remaining_time;

    if (distance <= 0) {
        distance = pcb->ship.remaining_time;
    }

    if (distance <= 0) {
        return 0;
    }

    int speed = pcb->ship.speed;

    if (speed <= 0) {
        speed = 1;
    }

    return (distance + speed - 1) / speed;
}



/**
 * @brief **[CALENDARIZACIÓN — SJF]** Compara dos barcos por Shortest Job First.
 *
 * @details
 * Criterio principal: menor `pcb_estimated_total_ticks()` (ceil(distancia/velocidad)).
 * Desempates: menor `arrival_time`, luego menor `ship.id`.
 *
 * @return 1 si @p a debe ejecutarse antes que @p b.
 */
static int is_better_sjf(
    const ship_thread_t* a,
    const ship_thread_t* b
) {
    if (a == 0) return 0;
    if (b == 0) return 1;

    int ta = pcb_estimated_total_ticks(a);
    int tb = pcb_estimated_total_ticks(b);

    if (ta != tb) {
        return ta < tb;
    }

    if (a->thread.arrival_time != b->thread.arrival_time) {
        return a->thread.arrival_time < b->thread.arrival_time;
    }

    return a->ship.id < b->ship.id;
}

/**
 * @brief **[CALENDARIZACIÓN — SRTN]** Compara por Shortest Remaining Time Next.
 *
 * @details
 * Usa `pcb_estimated_remaining_ticks()` (distancia restante / velocidad).
 * Permite preempción cuando un nuevo trabajo tiene menos tiempo restante
 * que el que ocupa el canal (lógica en `app_apply_srtn_preemption`).
 *
 * @return 1 si @p a es más urgente que @p b.
 */
static int is_better_srtn(
    const ship_thread_t* a,
    const ship_thread_t* b
) {
    if (a == 0) return 0;
    if (b == 0) return 1;

    int ta = pcb_estimated_remaining_ticks(a);
    int tb = pcb_estimated_remaining_ticks(b);

    if (ta != tb) {
        return ta < tb;
    }

    if (a->thread.arrival_time != b->thread.arrival_time) {
        return a->thread.arrival_time < b->thread.arrival_time;
    }

    return a->ship.id < b->ship.id;
}




/**
 * @brief **[CALENDARIZACIÓN — RTO / PATRULLA]** Orden entre patrullas en tiempo real.
 *
 * @details
 * Jerarquía: (1) menor `abs_deadline`, (2) menor `remaining_time`,
 * (3) menor `arrival_time`, (4) menor `ship.id`.
 * Las patrullas preemptan barcos normales vía `ship_scheduler_check_preemption`.
 */
static int is_better_patrol_rt(
    const ship_thread_t* a,
    const ship_thread_t* b
) {
    if (a == 0) return 0;
    if (b == 0) return 1;

    /*
     * 1. Menor deadline absoluto.
     */
    if (a->thread.abs_deadline > 0 &&
        b->thread.abs_deadline > 0 &&
        a->thread.abs_deadline != b->thread.abs_deadline) {

        return a->thread.abs_deadline < b->thread.abs_deadline;
    }

    /*
     * 2. Menor tiempo restante.
     */
    if (a->thread.remaining_time != b->thread.remaining_time) {
        return a->thread.remaining_time < b->thread.remaining_time;
    }

    /*
     * 3. Primero que llegó.
     */
    if (a->thread.arrival_time != b->thread.arrival_time) {
        return a->thread.arrival_time < b->thread.arrival_time;
    }

    /*
     * 4. ID menor como desempate fijo.
     */
    return a->ship.id < b->ship.id;
}

/**
 * @brief **[CALENDARIZACIÓN — PRIORITY / EDF / RR]** Delega comparación al motor ULT.
 */
static int is_better_by_ul_scheduler(const ship_thread_t* a, const ship_thread_t* b) {
    if (a == 0) return 0;
    if (b == 0) return 1;

    return ul_thread_scheduler_is_better(
        &g_ul_scheduler,
        &a->thread,
        &b->thread
    );
}

static int queue_waiting_count(const ul_thread_queue_t* q) {
    if (q == 0) return 0;
    return ul_thread_queue_size(q);
}

static int queue_has_waiting(const ul_thread_queue_t* q) {
    return queue_waiting_count(q) > 0;
}

static ul_thread_queue_t* queue_for_direction(int dir) {
    if (dir == DIR_LEFT_TO_RIGHT) {
        return &queue_left;
    }

    if (dir == DIR_RIGHT_TO_LEFT) {
        return &queue_right;
    }

    return 0;
}

static ship_thread_t* queue_peek_best_by(
    ul_thread_queue_t* q,
    ship_thread_better_fn better
) {
    if (q == 0 || better == 0 || ul_thread_queue_size(q) == 0) {
        return 0;
    }

    ship_thread_t* best = 0;

    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % UL_THREAD_QUEUE_MAX;
        ul_thread_t* thread = q->data[idx];
        ship_thread_t* p = thread_to_ship_thread(thread);

        if (p == 0) continue;

        if (best == 0 || better(p, best)) {
            best = p;
        }
    }

    return best;
}

static ship_thread_t* queue_select_best_by(
    ul_thread_queue_t* q,
    ship_thread_better_fn better
) {
    ship_thread_t* best = queue_peek_best_by(q, better);

    if (best == 0) {
        return 0;
    }

    (void)ul_thread_queue_remove(q, &best->thread);

    return best;
}

static ship_thread_t* queue_peek_best_patrol(ul_thread_queue_t* q) {
    if (q == 0 || ul_thread_queue_size(q) == 0) return 0;

    ship_thread_t* best = 0;

    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % UL_THREAD_QUEUE_MAX;
        ul_thread_t* thread = q->data[idx];
        ship_thread_t* p = thread_to_ship_thread(thread);

        if (!pcb_is_patrol(p)) continue;

        if (best == 0 || is_better_patrol_rt(p, best)) {
            best = p;
        }
    }

    return best;
}

static ship_thread_t* queue_select_best_patrol(ul_thread_queue_t* q) {
    ship_thread_t* best = queue_peek_best_patrol(q);

    if (best == 0) {
        return 0;
    }

    (void)ul_thread_queue_remove(q, &best->thread);

    return best;
}

static int pcb_wcet_ticks(const ship_thread_t* pcb) {
    if (pcb == 0) return 0;

    if (pcb->thread.wcet_ticks > 0) {
        return pcb->thread.wcet_ticks;
    }

    return pcb->ship.remaining_time;
}

static int pcb_period_ticks(const ship_thread_t* pcb) {
    if (pcb == 0) return 0;

    if (pcb->thread.period_ticks > 0) {
        return pcb->thread.period_ticks;
    }

    return pcb->thread.deadline;
}

static unsigned int edf_util_term_ppm(int wcet, int period) {
    return ul_thread_scheduler_edf_util_term_ppm(wcet, period);
}

static unsigned int edf_total_util_ppm(
    ship_thread_t* running,
    ship_thread_t* extra
) {
    unsigned long long total = 0;

    if (running != 0 && running->thread.state == UL_THREAD_RUNNING) {
        total += edf_util_term_ppm(
            pcb_wcet_ticks(running),
            pcb_period_ticks(running)
        );
    }

    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % UL_THREAD_QUEUE_MAX;
        ship_thread_t* p = thread_to_ship_thread(queue_left.data[idx]);

        total += edf_util_term_ppm(
            pcb_wcet_ticks(p),
            pcb_period_ticks(p)
        );
    }

    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % UL_THREAD_QUEUE_MAX;
        ship_thread_t* p = thread_to_ship_thread(queue_right.data[idx]);

        total += edf_util_term_ppm(
            pcb_wcet_ticks(p),
            pcb_period_ticks(p)
        );
    }

    if (extra != 0) {
        total += edf_util_term_ppm(
            pcb_wcet_ticks(extra),
            pcb_period_ticks(extra)
        );
    }

    if (total > 0xffffffffull) {
        return 0xffffffffu;
    }

    return (unsigned int)total;
}


/**
 * @brief **[CALENDARIZACIÓN]** Observa el mejor candidato en una dirección sin desencolar.
 *
 * @details
 * Orden de decisión:
 * 1. Si hay patrulla en la cola → mejor patrulla (`is_better_patrol_rt`).
 * 2. Según `current_policy`:
 *    - **FIFO / RR**: frente de cola (FCFS).
 *    - **PRIORITY / EDF**: mejor según ULT (`is_better_by_ul_scheduler`).
 *    - **SJF**: `is_better_sjf`.
 *    - **SRTN**: `is_better_srtn`.
 */
static ship_thread_t* peek_from_direction(int dir) {
    ul_thread_queue_t* q = queue_for_direction(dir);

    if (q == 0 || ul_thread_queue_is_empty(q)) {
        return 0;
    }

    /*
     * RTO/HARD:
     * si hay patrulla esperando en esta dirección,
     * se considera primero.
     */
    ship_thread_t* patrol = queue_peek_best_patrol(q);

    if (patrol != 0) {
        return patrol;
    }

    switch (current_policy) {
        case SHIP_SCHED_FIFO:
        case SHIP_SCHED_RR:
            return thread_to_ship_thread(ul_thread_queue_peek(q));

        case SHIP_SCHED_PRIORITY:
        case SHIP_SCHED_EDF:
            return queue_peek_best_by(q, is_better_by_ul_scheduler);

        case SHIP_SCHED_SJF:
            return queue_peek_best_by(q, is_better_sjf);

        case SHIP_SCHED_SRTN:
            return queue_peek_best_by(q, is_better_srtn);

        default:
            return 0;
    }
}

/**
 * @brief **[CALENDARIZACIÓN]** Desencola el mejor candidato según política activa.
 *
 * @details Misma lógica que `peek_from_direction()`, pero remueve el PCB de la cola.
 */
static ship_thread_t* select_from_direction(int dir) {
    ul_thread_queue_t* q = queue_for_direction(dir);

    if (q == 0 || ul_thread_queue_is_empty(q)) {
        return 0;
    }

    ship_thread_t* patrol = queue_select_best_patrol(q);

    if (patrol != 0) {
        return patrol;
    }

    switch (current_policy) {
        case SHIP_SCHED_FIFO:
        case SHIP_SCHED_RR:
            return thread_to_ship_thread(ul_thread_queue_dequeue(q));

        case SHIP_SCHED_PRIORITY:
        case SHIP_SCHED_EDF:
            return queue_select_best_by(q, is_better_by_ul_scheduler);

        case SHIP_SCHED_SJF:
            return queue_select_best_by(q, is_better_sjf);

        case SHIP_SCHED_SRTN:
            return queue_select_best_by(q, is_better_srtn);

        default:
            return 0;
    }
}

/**
 * @brief Inicializa el scheduler (colas por dirección + política + LEDs).
 *
 * @param policy Política de scheduling del curso.
 * @param config Configuración opcional (por ejemplo quantum de RR). Si es `NULL`
 *               se usan defaults.
 */
void ship_scheduler_init(
    sched_policy_t policy,
    const scheduler_config_t* config
) {
    ul_thread_queue_init(&queue_left);
    ul_thread_queue_init(&queue_right);

    leds_cola_init();

    current_policy = policy;

    current_config.rr_quantum_ticks =
        SHIP_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;

    if (config != 0) {
        current_config = *config;

        if (current_config.rr_quantum_ticks <= 0) {
            current_config.rr_quantum_ticks =
                SHIP_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;
        }
    }

    ul_sched_config_t ul_cfg;
    ul_cfg.rr_quantum_ticks = current_config.rr_quantum_ticks;

    ul_thread_scheduler_init(
        &g_ul_scheduler,
        to_ul_policy(policy),
        &ul_cfg
    );
}

/**
 * @brief Devuelve la política de scheduling actualmente activa.
 */

sched_policy_t ship_scheduler_get_policy(void) {
    return current_policy;
}

/**
 * @brief Encola un barco en la cola de su dirección y lo marca READY.
 *
 * @details
 * - No encola si el hilo ya está DONE.
 * - Encola de forma “unique” para evitar duplicados.
 *
 * @return 1 si se encoló, 0 si falló.
 */
int ship_scheduler_add(ship_thread_t* pcb) {
    if (pcb == 0) return 0;

    if (pcb->thread.state == UL_THREAD_DONE) {
        return 0;
    }

    pcb->thread.user_data = (void*)pcb;
    pcb->thread.priority = pcb->ship.priority;

    ul_thread_queue_t* target = queue_for_direction(pcb->ship.direction);

    if (target == 0) {
        os_logf(
            "SCHED: dirección inválida para barco %d",
            pcb->ship.id
        );
        return 0;
    }

    int enqueued = ul_thread_queue_enqueue_unique(
        target,
        &pcb->thread
    );

    if (!enqueued) {
        os_logf(
            "SCHED: cola llena, no se pudo encolar el barco %d",
            pcb->ship.id
        );
        return 0;
    }

    pcb->thread.state = UL_THREAD_READY;
    pcb->ship.state = STATE_READY;

    return 1;
}

/**
 * @brief Somete una tarea al scheduler (admisión lógica) y la encola.
 *
 * @details
 * Responsabilidades:
 * - Ajusta tiempos de llegada (`arrival_time`) y deadlines absolutos cuando
 *   aplica (EDF y patrullas).
 * - Para EDF evalúa admisibilidad con el test de utilización
 *   $U = \sum (C/T) \le 1$ (aprox. en PPM) e impide sobrecarga.
 * - Finalmente encola vía `ship_scheduler_add()`.
 *
 * @param pcb Tarea/barco a someter.
 * @param now_ticks Tick actual.
 * @param running Tarea actualmente ejecutando (para cómputo de U en EDF).
 * @return 1 si fue aceptada, 0 si fue rechazada (EDF overload u otros).
 */
int ship_scheduler_submit(
    ship_thread_t* pcb,
    int now_ticks,
    ship_thread_t* running
) {
    if (pcb == 0) return 0;

    pcb->thread.arrival_time = now_ticks;

    /*
     * No rellenar wcet_ticks globalmente.
     *
     * SJF y SRTN deben poder calcular:
     *   ceil(distancia / velocidad)
     *
     * Si aquí forzamos:
     *   wcet_ticks = remaining_time
     *
     * entonces todos los barcos empatan cuando tienen el mismo canal_length.
     */

    if (pcb->thread.period_ticks <= 0) {
        pcb->thread.period_ticks = pcb->thread.deadline;
    }

    if (pcb_is_patrol(pcb)) {
        pcb->thread.abs_deadline =
            pcb->thread.arrival_time + pcb->thread.deadline;
    }

    /*
     * ========================================================================
     *  ADMISIÓN EDF — deadline absoluto + test de utilización U = Σ(C/T) ≤ 1
     * ========================================================================
     */
    if (current_policy == SHIP_SCHED_EDF) {
        pcb->thread.abs_deadline =
            pcb->thread.arrival_time + pcb->thread.deadline;

        /*
         * Para EDF sí ocupamos C (WCET en ticks).
         * Si el usuario no define wcet_ticks, lo estimamos con velocidad.
         */
        if (pcb->thread.wcet_ticks <= 0) {
            int distance = pcb->ship.remaining_time;
            int speed = pcb->ship.speed;

            if (distance <= 0) {
                distance = pcb->thread.service_time;
            }

            if (distance <= 0) {
                distance = 1;
            }

            if (speed <= 0) {
                speed = 1;
            }

            pcb->thread.wcet_ticks =
                (distance + speed - 1) / speed;
        }

        unsigned int util_ppm = edf_total_util_ppm(running, pcb);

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
            pcb->thread.abs_deadline
        );
    }

    return ship_scheduler_add(pcb);
}

/**
 * @brief Selecciona y remueve el siguiente barco a despachar según flow + policy.
 *
 * @details
 * Calcula cuántos barcos esperan por cada lado, consulta `flow_control` para
 * determinar la dirección permitida, y luego selecciona el mejor elemento en
 * esa dirección según la política (y reglas de patrullas).
 */
ship_thread_t* ship_scheduler_select_next(
    flow_control_t* flow,
    int now_ticks
) {
    if (flow == 0) return 0;

    int left_waiting = queue_waiting_count(&queue_left);
    int right_waiting = queue_waiting_count(&queue_right);

    int dir = flow_control_select_direction(
        flow,
        left_waiting,
        right_waiting,
        now_ticks
    );

    return select_from_direction(dir);
}

/**
 * @brief Notificación post-despacho para contabilidad del scheduler (RR, etc.).
 */

void ship_scheduler_on_dispatch(ship_thread_t* pcb) {
    if (pcb == 0) return;

    if (pcb_is_patrol(pcb)) {
        pcb->thread.quantum = 0;
        return;
    }

    ul_thread_scheduler_on_dispatch(
        &g_ul_scheduler,
        &pcb->thread
    );
}

/**
 * @brief **[CALENDARIZACIÓN — PREEMPCIÓN]** Evalúa si el ejecutando debe ceder CPU.
 *
 * @details
 * - **Patrulla vs normal**: retorna `SCHED_PREEMPT_PATROL`.
 * - **Patrulla vs patrulla**: solo si `is_better_patrol_rt(best, running)`.
 * - **Resto**: delega a ULT → PRIORITY, SRTN, EDF o `SCHED_PREEMPT_RR_QUANTUM`.
 *
 * @param flow Control de flujo (para `peek_best` sin mutar estado real en otras APIs).
 * @param now_ticks Tick actual.
 * @param running PCB del barco dentro del canal.
 */
scheduler_preempt_reason_t ship_scheduler_check_preemption(
    flow_control_t* flow,
    int now_ticks,
    ship_thread_t* running
) {
    if (running == 0) {
        return SCHED_PREEMPT_NONE;
    }

    ship_thread_t* best = ship_scheduler_peek_best(flow, now_ticks);

    if (best == 0) {
        return SCHED_PREEMPT_NONE;
    }

    /*
     * Patrullas: preemptan solo si están en el sentido permitido por flow_control.
     * Si hay barcos dentro en otro sentido, no se fuerza mezcla de direcciones.
     */
    if (pcb_is_patrol(best)) {
        if (!pcb_is_patrol(running)) {
            return SCHED_PREEMPT_PATROL;
        }

        if (is_better_patrol_rt(best, running)) {
            return SCHED_PREEMPT_PATROL;
        }
    }

    if (pcb_is_patrol(running)) {
        return SCHED_PREEMPT_NONE;
    }

    ul_sched_preempt_reason_t ul_reason =
        ul_thread_scheduler_check_preemption(
            &g_ul_scheduler,
            &running->thread,
            &best->thread
        );

    switch (ul_reason) {
        case UL_PREEMPT_PRIORITY:
            return SCHED_PREEMPT_PRIORITY;

        case UL_PREEMPT_SRTN:
            return SCHED_PREEMPT_SRTN;

        case UL_PREEMPT_EDF:
            return SCHED_PREEMPT_EDF;

        case UL_PREEMPT_RR_QUANTUM:
            return SCHED_PREEMPT_RR_QUANTUM;

        case UL_PREEMPT_NONE:
        default:
            return SCHED_PREEMPT_NONE;
    }
}


/**
 * @brief Consulta el mejor candidato global sin desencolar ni alterar `flow` real.
 * @details Copia `flow` antes de `flow_control_select_direction` para no mutar equidad/letrero.
 */
ship_thread_t* ship_scheduler_peek_best(
    flow_control_t* flow,
    int now_ticks
) {
    if (flow == 0) return 0;

    int left_waiting = queue_waiting_count(&queue_left);
    int right_waiting = queue_waiting_count(&queue_right);

    /*
     * IMPORTANTE:
     * Usamos copia para no mutar el flow real.
     * peek_best solo consulta, no debe cambiar dirección,
     * contadores ni estado del letrero/equidad.
     */
    flow_control_t flow_copy = *flow;

    int dir = flow_control_select_direction(
        &flow_copy,
        left_waiting,
        right_waiting,
        now_ticks
    );

    return peek_from_direction(dir);
}


/**
 * @brief Tick de scheduler (RR quantum principalmente).
 *
 * @details
 * Para RR, decrementa quantum y reporta si se agotó.
 * Para otras políticas, normalmente retorna NONE.
 */
scheduler_preempt_reason_t ship_scheduler_tick(ship_thread_t* running) {
    if (running == 0) {
        return SCHED_PREEMPT_NONE;
    }

    if (pcb_is_patrol(running)) {
        return SCHED_PREEMPT_NONE;
    }

    ul_sched_preempt_reason_t reason =
        ul_thread_scheduler_tick(
            &g_ul_scheduler,
            &running->thread
        );

    switch (reason) {
        case UL_PREEMPT_RR_QUANTUM:
            return SCHED_PREEMPT_RR_QUANTUM;

        case UL_PREEMPT_NONE:
        default:
            return SCHED_PREEMPT_NONE;
    }
}




static int priority_to_pwm(int priority) {
    if (priority <= 0) return 35;
    if (priority == 1) return 100;
    if (priority == 2) return 250;
    return 255;
}

static void build_led_snapshot_from_queue(
    ul_thread_queue_t* q,
    leds_cola_snapshot_t* out
) {
    if (out == 0) return;

    for (int i = 0; i < LEDS_COLA_MAX_POS; i++) {
        out->pwm[i] = 0;
    }

    if (q == 0) return;

    int n = ul_thread_queue_size(q);
    if (n > LEDS_COLA_MAX_POS) {
        n = LEDS_COLA_MAX_POS;
    }

    for (int i = 0; i < n; i++) {
        int idx = (q->front + i) % UL_THREAD_QUEUE_MAX;
        ul_thread_t* thread = q->data[idx];
        ship_thread_t* st = thread_to_ship_thread(thread);

        if (st == 0) {
            out->pwm[i] = 0;
        } else {
            /*
             * En SIM/PC se mantiene el PWM para no cambiar la simulación.
             * En HW (ARDUINO/ESP32) se codifica la prioridad cruda para que
             * el backend NeoPixel asigne colores.
             */
#if defined(ARDUINO)
            out->pwm[i] = st->ship.priority;
#else
            out->pwm[i] = priority_to_pwm(st->ship.priority);
#endif
        }
    }
}

/**
 * @brief Publica snapshots para LEDs de cola (izquierda/derecha).
 *
 * @details
 * Representa visualmente los primeros `LEDS_COLA_MAX_POS` elementos de cada
 * cola. En HW se publica “prioridad cruda” para que la plataforma asigne
 * colores; en simulación se mantiene PWM (0..255) para compatibilidad.
 */
void ship_scheduler_update_leds(void) {
    leds_cola_snapshot_t left;
    leds_cola_snapshot_t right;

    build_led_snapshot_from_queue(&queue_left, &left);
    build_led_snapshot_from_queue(&queue_right, &right);

    leds_cola_publish_snapshots(&left, &right);
}

/**
 * @brief Indica si hay una patrulla esperando en una dirección específica.
 */
int ship_scheduler_has_patrol_waiting_in_direction(
    int dir
) {
    ul_thread_queue_t* q = queue_for_direction(dir);

    if (q == 0) {
        return 0;
    }

    return queue_peek_best_patrol(q) != 0;
}

/**
 * @brief Indica si existe al menos una patrulla esperando (cualquier dirección).
 */
int ship_scheduler_has_patrol_waiting(void) {
    return ship_scheduler_has_patrol_waiting_in_direction(DIR_LEFT_TO_RIGHT) ||
           ship_scheduler_has_patrol_waiting_in_direction(DIR_RIGHT_TO_LEFT);
}

/**
 * @brief Selecciona la dirección de la patrulla “más urgente” si hay en ambos lados.
 *
 * @return DIR_LEFT_TO_RIGHT / DIR_RIGHT_TO_LEFT, o `FLOW_DIR_NONE` si no hay.
 */
int ship_scheduler_select_patrol_direction(void) {
    ship_thread_t* left_patrol =
        queue_peek_best_patrol(&queue_left);

    ship_thread_t* right_patrol =
        queue_peek_best_patrol(&queue_right);

    if (left_patrol == 0 && right_patrol == 0) {
        return FLOW_DIR_NONE;
    }

    if (left_patrol != 0 && right_patrol == 0) {
        return DIR_LEFT_TO_RIGHT;
    }

    if (left_patrol == 0 && right_patrol != 0) {
        return DIR_RIGHT_TO_LEFT;
    }

    /*
     * Si hay patrullas en ambos lados,
     * gana la más urgente según criterio RTO.
     */
    if (is_better_patrol_rt(left_patrol, right_patrol)) {
        return DIR_LEFT_TO_RIGHT;
    }

    return DIR_RIGHT_TO_LEFT;
}

/**
 * @brief Cantidad de barcos esperando por la izquierda.
 */
int ship_scheduler_left_waiting(void) {
    return queue_waiting_count(&queue_left);
}

/**
 * @brief Cantidad de barcos esperando por la derecha.
 */
int ship_scheduler_right_waiting(void) {
    return queue_waiting_count(&queue_right);
}

/**
 * @brief Consulta a `flow_control` para seleccionar la dirección permitida.
 */
int ship_scheduler_select_direction(
    flow_control_t* flow,
    int now_ticks
) {
    if (flow == 0) return FLOW_DIR_NONE;

    int left_waiting = ship_scheduler_left_waiting();
    int right_waiting = ship_scheduler_right_waiting();

    return flow_control_select_direction(
        flow,
        left_waiting,
        right_waiting,
        now_ticks
    );
}

/**
 * @brief Consulta (sin remover) el próximo barco en una dirección.
 *
 * @details Respeta reglas de patrullas: si hay patrulla esperando, se devuelve ella.
 */
ship_thread_t* ship_scheduler_peek_next_in_direction(
    int dir
) {
    return peek_from_direction(dir);
}

/**
 * @brief Remueve y retorna el próximo barco en una dirección.
 *
 * @details Respeta reglas de patrullas: si hay patrulla esperando, se selecciona ella.
 */
ship_thread_t* ship_scheduler_take_next_in_direction(
    int dir
) {
    return select_from_direction(dir);
}

/**
 * @brief Despierta la tarea/hilo del barco para ejecutar un paso lógico.
 *
 * @details
 * Solo aplica si el hilo está en estado RUNNING; en otros estados se ignora.
 */

void ship_scheduler_wake_ship(
    ship_thread_t* ship_thread
) {
    if (ship_thread == 0) return;

    if (ship_thread->thread.state != UL_THREAD_RUNNING) {
        return;
    }

    ul_thread_backend_wake(&ship_thread->thread);
}

/** @brief Wrapper de compatibilidad; ver `ship_scheduler_wake_ship()`. */
void ship_scheduler_wake_running(
    ship_thread_t* running
) {
    ship_scheduler_wake_ship(running);
}

/**
 * @brief Convierte `scheduler_preempt_reason_t` a texto legible (español).
 */
const char* scheduler_preempt_reason_to_str_es(
    scheduler_preempt_reason_t reason
) {
    switch (reason) {
        case SCHED_PREEMPT_PATROL:
            return "patrulla (tiempo real)";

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