/**
 * @file scheduler_fcfs.h
 * @brief Interfaz pública del planificador FCFS.
 */

#ifndef OS_SCHEDULER_FCFS_H
#define OS_SCHEDULER_FCFS_H

#include "os/scheduler/scheduler_ops.h"

/**
 * @brief Obtiene la tabla de operaciones asociada al planificador FCFS.
 *
 * La estructura devuelta encapsula la política First Come, First Served,
 * donde el siguiente barco a ejecutar es el que llegó primero a la cola de listos.
 *
 * @return const scheduler_ops_t* Puntero constante a la tabla de operaciones del planificador.
 */
const scheduler_ops_t* scheduler_fcfs_get_ops(void);

#endif