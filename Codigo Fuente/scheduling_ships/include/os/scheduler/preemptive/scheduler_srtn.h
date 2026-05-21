/**
 * @file scheduler_srtn.h
 * @brief Interfaz pública del planificador SRTN.
 */

#ifndef SCHEDULER_SRTN_H
#define SCHEDULER_SRTN_H

#include "os/scheduler/scheduler_ops.h"

/**
 * @brief Obtiene la tabla de operaciones asociada al planificador SRTN.
 *
 * Esta función expone el conjunto de callbacks y funciones auxiliares que
 * implementan la política Shortest Remaining Time Next.
 *
 * @return const scheduler_ops_t* Puntero constante a la tabla de operaciones del planificador.
 */
const scheduler_ops_t* scheduler_srtn_get_ops(void);

#endif