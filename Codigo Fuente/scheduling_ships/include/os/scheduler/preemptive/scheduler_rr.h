/**
 * @file scheduler_rr.h
 * @brief Interfaz pública del planificador Round Robin.
 */

#ifndef OS_SCHEDULER_RR_H
#define OS_SCHEDULER_RR_H

#include "os/scheduler/scheduler_ops.h"
#include "os/scheduler/ship_scheduler.h"

/**
 * @brief Obtiene la tabla de operaciones asociada al planificador Round Robin.
 *
 * La estructura devuelta contiene las funciones específicas para ejecutar la
 * política RR, incluyendo la selección del siguiente barco y el manejo del quantum.
 *
 * @return const scheduler_ops_t* Puntero constante a la tabla de operaciones del planificador.
 */
const scheduler_ops_t* scheduler_rr_get_ops(void);
// void scheduler_rr_apply_quantum_tick(ship_scheduler_t* scheduler);

#endif