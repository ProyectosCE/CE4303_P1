/**
 * @file ship_task.h
 * @brief Declaraciones y estructuras para la gestión de tareas de barcos.
 */

#ifndef OS_SHIP_TASK_H
#define OS_SHIP_TASK_H

#include "os/ship.h"
#include "os/canal.h"

/**
 * @brief Resultados posibles de un paso de tarea de un barco.
 */
typedef enum {
    SHIP_STEP_NO_ACTION = 0, /**< No se realizó ninguna acción. */
    SHIP_STEP_MOVED, /**< El barco se movió exitosamente. */
    SHIP_STEP_BLOCKED, /**< El barco está bloqueado y no puede moverse. */
    SHIP_STEP_EXITED, /**< El barco salió del canal. */
    SHIP_STEP_DONE, /**< El barco completó su tarea. */
    SHIP_STEP_PREEMPT_REQUESTED, /**< Se solicitó la preempción del barco. */
    SHIP_STEP_ERROR /**< Ocurrió un error durante el paso de tarea. */
} ship_step_result_t;

/**
 * @brief Prepara un barco para el siguiente tick.
 *
 * @param ship Puntero al barco a preparar.
 */
void ship_task_prepare_tick(ship_t* ship);

/**
 * @brief Verifica si un barco puede ejecutar su tarea.
 *
 * @param ship Puntero al barco a verificar.
 * @return int 1 si el barco puede ejecutar su tarea, 0 en caso contrario.
 */
int ship_task_can_run(const ship_t* ship);

/**
 * @brief Ejecuta un paso de tarea para un barco en el canal.
 *
 * @param canal Puntero al canal donde se encuentra el barco.
 * @param ship Puntero al barco a procesar.
 * @param current_tick Tick actual.
 * @return ship_step_result_t Resultado del paso de tarea.
 */
ship_step_result_t ship_task_step(
    canal_t* canal,
    ship_t* ship,
    int current_tick
);

/**
 * @brief Convierte un resultado de paso de tarea a su representación en cadena.
 *
 * @param result Resultado del paso de tarea.
 * @return const char* Representación en cadena del resultado.
 */
const char* ship_step_result_to_string(
    ship_step_result_t result
);

#endif