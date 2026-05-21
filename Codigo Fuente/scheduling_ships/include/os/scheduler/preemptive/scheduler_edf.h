/**
 * @file scheduler_edf.h
 * @brief Interfaz pública del planificador EDF.
 */

#ifndef SCHEDULER_EDF_H
#define SCHEDULER_EDF_H

#include "os/scheduler/scheduler_ops.h"

/**
 * @brief Obtiene la tabla de operaciones asociada al planificador EDF.
 *
 * Esta función expone la configuración de callbacks y comparadores usados por
 * la política Earliest Deadline First.
 *
 * @return const scheduler_ops_t* Puntero constante a la tabla de operaciones del planificador.
 */
const scheduler_ops_t* scheduler_edf_get_ops(void);

#endif