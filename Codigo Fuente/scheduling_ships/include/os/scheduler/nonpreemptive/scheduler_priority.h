/**
 * @file scheduler_priority.h
 * @brief Interfaz pública del planificador por prioridad.
 */

#ifndef OS_SCHEDULER_PRIORITY_H
#define OS_SCHEDULER_PRIORITY_H

#include "os/scheduler/scheduler_ops.h"

/**
 * @brief Obtiene la tabla de operaciones asociada al planificador por prioridad.
 *
 * La política selecciona el barco con mejor prioridad según los criterios definidos
 * por las operaciones auxiliares del módulo.
 *
 * @return const scheduler_ops_t* Puntero constante a la tabla de operaciones del planificador.
 */
const scheduler_ops_t* scheduler_priority_get_ops(void);

#endif