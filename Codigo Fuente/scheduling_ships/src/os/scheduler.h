#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "pcb.h"

/**
 * @file scheduler.h
 * @brief API del calendarizador (scheduler) del sistema.
 *
 * @details
 * Este módulo implementa varias políticas de calendarización para seleccionar
 * el siguiente proceso (barco) a ejecutar en el canal. El scheduler mantiene
 * dos colas internas (una por dirección) y expone una API minimalista para:
 *
 * - Inicializar una política y su configuración.
 * - Encolar procesos listos.
 * - Liberar (submit/release) nuevos procesos con su tiempo actual (tick).
 * - Seleccionar el siguiente proceso a ejecutar.
 * - Determinar si corresponde preempción según la política.
 * - Consumir el quantum de RR de forma centralizada (1 vez por tick).
 *
 * Notas de diseño:
 * - La política actual se configura una única vez en `scheduler_init()`.
 * - En EDF se aplica control de admisión clásico con U = Σ(C/T) <= 1.
 * - El scheduler NO interactúa con hardware ni delays: solo maneja estructuras
 *   y decisiones de calendarización.
 */

// Políticas disponibles
typedef enum {
    SHIP_SCHED_FIFO,
    SHIP_SCHED_PRIORITY,
    SHIP_SCHED_SJF,
    SHIP_SCHED_SRTN,
    SHIP_SCHED_EDF,
    SHIP_SCHED_RR
} sched_policy_t;

/**
 * @brief Configuración del scheduler.
 *
 * @details
 * Se separa la configuración de la lógica para evitar valores "alambrados".
 * Por ejemplo, el quantum de RR puede variarse sin tocar el scheduler.
 */

// Configuración del scheduler (evita valores "alambrados")
#define SCHEDULER_DEFAULT_RR_QUANTUM_TICKS 3

typedef struct {
    int rr_quantum_ticks;
} scheduler_config_t;

/**
 * @brief Razón de preempción reportada por el scheduler.
 *
 * @details
 * El `app_loop` puede pedir al scheduler una decisión de preempción y, si
 * aplica, imprimir un motivo técnico entendible para depuración.
 */

typedef enum {
    SCHED_PREEMPT_NONE = 0,
    SCHED_PREEMPT_PATROL,
    SCHED_PREEMPT_PRIORITY,
    SCHED_PREEMPT_SRTN,
    SCHED_PREEMPT_EDF,
    SCHED_PREEMPT_RR_QUANTUM
} scheduler_preempt_reason_t;

/**
 * @brief Inicializa el scheduler.
 * @param policy Política de calendarización a utilizar.
 * @param config Configuración (puede ser NULL para defaults).
 */
void scheduler_init(sched_policy_t policy, const scheduler_config_t* config);

/**
 * @brief Retorna la política de calendarización activa.
 */
sched_policy_t scheduler_get_policy(void);

/**
 * @brief Encola un proceso en estado READY.
 *
 * @details
 * Coloca el PCB en la cola de su dirección. Si la cola está llena, el proceso
 * no se encola.
 */
void scheduler_add(pcb_t* pcb);

// Submit de nuevas tareas (release/arribo). En EDF aplica control de admisión
// con el test U = sum(C_i/T_i) <= 1 y calcula deadline absoluto.
// running puede ser NULL si no hay tarea ejecutándose.
/**
 * @brief Libera (release) una tarea nueva al sistema en el tiempo `now_ticks`.
 *
 * @param pcb PCB a liberar.
 * @param now_ticks Tick actual del sistema.
 * @param running PCB actualmente ejecutándose (o NULL).
 *
 * @return 1 si la tarea fue aceptada/encolada, 0 si fue rechazada.
 *
 * @details
 * - Actualiza `arrival_time`.
 * - En EDF calcula `abs_deadline` y aplica control de admisión U <= 1.
 * - Si no es EDF, simplemente encola.
 */
int scheduler_submit(pcb_t* pcb, int now_ticks, pcb_t* running);

/**
 * @brief Mira (sin remover) el "mejor" proceso según la política.
 * @return PCB candidato o NULL si no hay procesos listos.
 */
pcb_t* scheduler_peek_best(void);

/**
 * @brief Selecciona (remueve de cola) el siguiente proceso a despachar.
 * @return PCB seleccionado o NULL si no hay procesos listos.
 */
pcb_t* scheduler_select_next(void);

/**
 * @brief Actualiza la visualizacion de colas en LEDs.
 */
void scheduler_update_leds(void);

// Hooks para desacoplar el app loop de detalles por política
/**
 * @brief Hook llamado al despachar un PCB al canal.
 *
 * @details
 * Permite inicializar campos dependientes de la política sin que `app` conozca
 * esos detalles. Ejemplo: seteo del quantum inicial en RR.
 */
void scheduler_on_dispatch(pcb_t* pcb);

/**
 * @brief Evalúa si corresponde preemptar el proceso actualmente ejecutándose.
 *
 * @param running Proceso en ejecución.
 * @return Razón de preempción o `SCHED_PREEMPT_NONE`.
 */
scheduler_preempt_reason_t scheduler_check_preemption(pcb_t* running);

/**
 * @brief Avanza 1 tick de contabilidad del scheduler.
 *
 * @details
 * En RR, consume el quantum exactamente una vez por tick. Si el quantum llega
 * a 0, indica que corresponde un cambio de contexto.
 */
scheduler_preempt_reason_t scheduler_tick(pcb_t* running);

#if defined(ARDUINO)
/**
 * @brief Despierta (wake) la vTask asociada al proceso en ejecución.
 *
 * @details
 * Punto 3 del refactor:
 * - Cuando el barco está READY debe estar dormido (bloqueado en su vTask).
 * - Cuando está RUNNING, el calendarizador lo despierta para ejecutar 1 "paso".
 *
 * Esta función es deliberadamente no-op si:
 * - `running` es NULL,
 * - no hay task_handle asociado,
 * - o el estado no es RUNNING.
 */
void scheduler_wake_running(pcb_t* running);
#endif

/**
 * @brief Traduce una razón de preempción a texto en español.
 */
const char* scheduler_preempt_reason_to_str_es(scheduler_preempt_reason_t reason);

#endif
