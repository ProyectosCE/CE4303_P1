/**
 * @file scheduler_sjf.h
 * @brief Interfaz pública del planificador SJF.
 */

#ifndef SCHEDULER_SJF_H
#define SCHEDULER_SJF_H

#include "os/scheduler/scheduler_ops.h"

/**
 * @brief Obtiene la tabla de operaciones asociada al planificador SJF.
 *
 * La estructura devuelta implementa la política Shortest Job First, que prioriza
 * el barco con menor tiempo estimado total de atención.
 *
 * @return const scheduler_ops_t* Puntero constante a la tabla de operaciones del planificador.
 */
const scheduler_ops_t* scheduler_sjf_get_ops(void);

#endif