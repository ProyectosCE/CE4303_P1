#ifndef UL_THREAD_SCHEDULER_H
#define UL_THREAD_SCHEDULER_H

#include "ul_thread.h"

/**
 * @file ul_thread_scheduler.h
 * @brief Políticas de planificación y reglas de preemption.
 * @ingroup ult
 *
 * Este módulo encapsula la lógica para comparar hilos (`is_better`), inicializar
 * contadores al despachar (`on_dispatch`) y decidir causas de preemption en
 * políticas con interrupción (prioridad, SRTN, EDF y RR por quantum).
 */

#ifdef __cplusplus
extern "C" {
#endif

#define UL_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS 2
#define UL_SCHED_EDF_UTIL_SCALE_PPM 1000000u

/**
 * @brief Políticas soportadas por el scheduler.
 */
typedef enum {
    /** FIFO sin preemption (orden de llegada). */
    UL_SCHED_FIFO = 0,
    /** Prioridad fija (mayor valor => más prioridad). */
    UL_SCHED_PRIORITY,
    /** Shortest Job First (no preemptivo). */
    UL_SCHED_SJF,
    /** Shortest Remaining Time Next (preemptivo). */
    UL_SCHED_SRTN,
    /** Earliest Deadline First (preemptivo por deadlines absolutos). */
    UL_SCHED_EDF,
    /** Round Robin (preemptivo por quantum). */
    UL_SCHED_RR
} ul_sched_policy_t;

/**
 * @brief Motivo de preemption reportado por la lógica del scheduler.
 */
typedef enum {
    UL_PREEMPT_NONE = 0,
    UL_PREEMPT_PRIORITY,
    UL_PREEMPT_SRTN,
    UL_PREEMPT_EDF,
    UL_PREEMPT_RR_QUANTUM
} ul_sched_preempt_reason_t;

/**
 * @brief Configuración específica por política.
 */
typedef struct {
    /** Quantum (en ticks) usado por RR. Si <= 0 se usa el valor por defecto. */
    int rr_quantum_ticks;
} ul_sched_config_t;

/**
 * @brief Instancia de scheduler: política + configuración.
 */
typedef struct {
    ul_sched_policy_t policy;
    ul_sched_config_t config;
} ul_thread_scheduler_t;

/**
 * @brief Inicializa el scheduler.
 *
 * Si `config` es NULL se aplican valores por defecto. Actualmente:
 * - RR: quantum por defecto `UL_SCHEDULER_DEFAULT_RR_QUANTUM_TICKS`
 *
 * @param scheduler Scheduler a inicializar (no NULL).
 * @param policy Política seleccionada.
 * @param config Configuración opcional (puede ser NULL).
 */
void ul_thread_scheduler_init(
    ul_thread_scheduler_t* scheduler,
    ul_sched_policy_t policy,
    const ul_sched_config_t* config
);

/**
 * @brief Compara dos hilos según la política actual.
 *
 * @param scheduler Scheduler (no NULL).
 * @param a Hilo candidato A (si es NULL => no es mejor).
 * @param b Hilo candidato B (si es NULL => A es mejor).
 * @return 1 si A es "mejor" que B para ejecutarse, 0 en caso contrario.
 */
int ul_thread_scheduler_is_better(
    const ul_thread_scheduler_t* scheduler,
    const ul_thread_t* a,
    const ul_thread_t* b
);

/**
 * @brief Hook llamado al despachar un hilo como "running".
 *
 * Principal uso: cargar el contador de quantum en RR.
 *
 * @param scheduler Scheduler (no NULL).
 * @param thread Hilo a despachar (no NULL).
 */
void ul_thread_scheduler_on_dispatch(
    const ul_thread_scheduler_t* scheduler,
    ul_thread_t* thread
);

/**
 * @brief Determina si debe preemptarse el hilo en ejecución.
 *
 * Compara el hilo `running` contra el mejor candidato listo `best_ready`.
 *
 * @param scheduler Scheduler (no NULL).
 * @param running Hilo actualmente ejecutándose (no NULL).
 * @param best_ready Mejor hilo listo (no NULL).
 * @return Motivo de preemption o `UL_PREEMPT_NONE`.
 */
ul_sched_preempt_reason_t ul_thread_scheduler_check_preemption(
    const ul_thread_scheduler_t* scheduler,
    const ul_thread_t* running,
    const ul_thread_t* best_ready
);

/**
 * @brief Avanza 1 tick de tiempo para el hilo en ejecución.
 *
 * Actualmente solo RR utiliza este tick para decrementar `thread->quantum`.
 *
 * @param scheduler Scheduler (no NULL).
 * @param running Hilo ejecutándose (no NULL).
 * @return Motivo de preemption por tick (p.ej. quantum expirado) o NONE.
 */
ul_sched_preempt_reason_t ul_thread_scheduler_tick(
    const ul_thread_scheduler_t* scheduler,
    ul_thread_t* running
);

/**
 * @brief Obtiene el WCET (en ticks) del hilo.
 * @details Si `thread->wcet_ticks` no está configurado (>0), usa `service_time`.
 */
int ul_thread_scheduler_wcet_ticks(const ul_thread_t* thread);

/**
 * @brief Obtiene el período (en ticks) del hilo.
 * @details Si `thread->period_ticks` no está configurado (>0), usa `deadline`.
 */
int ul_thread_scheduler_period_ticks(const ul_thread_t* thread);

/**
 * @brief Calcula el término de utilización EDF en partes por millón (ppm).
 *
 * Se computa como:
 * $$\lceil (WCET \cdot SCALE) / Periodo \rceil$$
 * con `SCALE = UL_SCHED_EDF_UTIL_SCALE_PPM`.
 *
 * @param wcet_ticks WCET en ticks (si <=0 retorna 0).
 * @param period_ticks Período en ticks (si <=0 retorna >SCALE).
 * @return Utilización en ppm; valores >SCALE indican sobrecarga (>= 100%).
 */
unsigned int ul_thread_scheduler_edf_util_term_ppm(
    int wcet_ticks,
    int period_ticks
);

#ifdef __cplusplus
}
#endif

#endif