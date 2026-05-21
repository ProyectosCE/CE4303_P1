/**
 * @file scheduler_priority.c
 * @brief Politica no preemptiva basada en prioridad.
 *
 * Esta variante siempre extrae de READY el barco con mayor prioridad
 * configurada. Si dos barcos tienen la misma prioridad, se aplica el criterio
 * de desempate comun por llegada e identificador.
 */

#include "os/scheduler/nonpreemptive/scheduler_priority.h"

static const scheduler_ops_t g_scheduler_priority_ops = {
    .name = "PRIORITY",
    .kind = SCHEDULER_PRIORITY,
    .preemptive = 0,
    .select_next = scheduler_ops_select_by_priority,
    .should_preempt = 0,
    .choose_preemption_victim = 0,
    .on_ship_admitted = scheduler_ops_noop_on_ship_admitted,
    .on_ship_moved = scheduler_ops_noop_on_ship_moved,
    .on_tick = scheduler_ops_noop_on_tick
};

/**
 * @brief Devuelve la tabla de operaciones de la politica por prioridad.
 * @return Tabla estatica de la politica PRIORITY.
 */
const scheduler_ops_t* scheduler_priority_get_ops(void) {
    return &g_scheduler_priority_ops;
}