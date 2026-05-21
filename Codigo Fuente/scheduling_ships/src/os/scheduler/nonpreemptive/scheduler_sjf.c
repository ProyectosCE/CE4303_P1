/**
 * @file scheduler_sjf.c
 * @brief Politica SJF no preemptiva.
 *
 * SJF (Shortest Job First) selecciona el barco listo con menor costo total
 * estimado de servicio. La decision se toma antes de admitir el barco al canal
 * y, una vez dentro, la politica no intenta interrumpirlo.
 */

#include "os/scheduler/nonpreemptive/scheduler_sjf.h"

#include "os/scheduler/ship_scheduler.h"

/**
 * @brief Indica que SJF no realiza preemption.
 * @param scheduler Calendarizador en ejecucion, no utilizado.
 * @param active_ship Barco activo, no utilizado.
 * @param ready_candidate Barco listo, no utilizado.
 * @return Siempre 0 porque SJF es no preemptivo.
 */
static int scheduler_sjf_should_preempt(
    struct ship_scheduler* scheduler,
    const ship_t* active_ship,
    const ship_t* ready_candidate
) {
    (void)scheduler;
    (void)active_ship;
    (void)ready_candidate;

    return 0;
}

/**
 * @brief Indica que SJF nunca selecciona una victima de preemption.
 * @param scheduler Calendarizador en ejecucion, no utilizado.
 * @return Siempre NULL porque la politica no expulsa barcos activos.
 */
static ship_t* scheduler_sjf_choose_preemption_victim(
    struct ship_scheduler* scheduler
) {
    (void)scheduler;
    return 0;
}

/**
 * @brief Devuelve la tabla de operaciones de la politica SJF.
 * @return Tabla estatica de la politica Shortest Job First.
 */
static const scheduler_ops_t g_scheduler_sjf_ops = {
    .name = "SJF",
    .kind = SCHEDULER_SJF,
    .preemptive = 0,

    .select_next = scheduler_ops_select_by_sjf,
    .should_preempt = scheduler_sjf_should_preempt,
    .choose_preemption_victim = scheduler_sjf_choose_preemption_victim,

    .on_ship_admitted = scheduler_ops_noop_on_ship_admitted,
    .on_ship_moved = scheduler_ops_noop_on_ship_moved,
    .on_tick = scheduler_ops_noop_on_tick
};

const scheduler_ops_t* scheduler_sjf_get_ops(void) {
    return &g_scheduler_sjf_ops;
}