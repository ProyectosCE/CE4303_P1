/**
 * @file ship_task.c
 * @brief Rutinas de ejecucion de un barco como tarea planificable.
 *
 * Este modulo encapsula el avance de un barco dentro del canal y la evaluacion
 * de su capacidad para seguir ejecutandose en cada tick.
 */

#include "os/ship_task.h"

/**
 * @brief Prepara el barco para procesar un nuevo tick.
 * @param ship Barco a preparar.
 */
void ship_task_prepare_tick(ship_t* ship) {
    if (ship == 0) return;

    ship_prepare_for_tick(ship);
}

/**
 * @brief Indica si un barco puede avanzar en el tick actual.
 * @param ship Barco a evaluar.
 * @return 1 si el barco esta listo para ejecutar movimiento.
 */
int ship_task_can_run(const ship_t* ship) {
    if (ship == 0) return 0;

    if (ship->state != SHIP_IN_CANAL) {
        return 0;
    }

    if (ship->thread.state != UL_THREAD_RUNNING) {
        return 0;
    }

    if (ship->moves_budget <= 0) {
        return 0;
    }

    if (ship->thread.remaining_time <= 0) {
        return 0;
    }

    if (ship->preempt_requested) {
        return 0;
    }

    return 1;
}

/**
 * @brief Ejecuta un paso de avance del barco dentro del canal.
 * @param canal Canal sobre el que se mueve el barco.
 * @param ship Barco a ejecutar.
 * @param current_tick Tick actual de simulacion.
 * @return Resultado de avance o de bloqueo.
 */
ship_step_result_t ship_task_step(
    canal_t* canal,
    ship_t* ship,
    int current_tick
) {
    if (canal == 0 || ship == 0) {
        return SHIP_STEP_ERROR;
    }

    if (!ship_task_can_run(ship)) {
        return SHIP_STEP_NO_ACTION;
    }

    //int quantum_before = ship->thread.quantum;

    canal_move_result_t canal_result =
        canal_try_move_ship_one_position(
            canal,
            ship,
            current_tick
        );

    switch (canal_result) {
        case CANAL_MOVE_MOVED:
            /*
             * Solo marcamos preempción por quantum si antes del movimiento
             * el barco tenía quantum positivo.
             *
             * Esto evita que schedulers no-RR, cuyo quantum puede estar en 0,
             * generen preempciones falsas.
             */
            
            /* if (
                quantum_before > 0 &&
                ship->thread.quantum == 0 &&
                ship->thread.remaining_time > 0
            ) {
                ship->preempt_requested = 1;
                return SHIP_STEP_PREEMPT_REQUESTED;
            }*/

            return SHIP_STEP_MOVED;

        case CANAL_MOVE_BLOCKED:
            return SHIP_STEP_BLOCKED;

        case CANAL_MOVE_EXITED:
            return SHIP_STEP_EXITED;

        case CANAL_MOVE_DONE:
            return SHIP_STEP_DONE;

        case CANAL_MOVE_NO_ACTION:
            return SHIP_STEP_NO_ACTION;

        case CANAL_MOVE_ERROR:
        default:
            return SHIP_STEP_ERROR;
    }
}

/**
 * @brief Convierte un resultado de paso a una cadena legible.
 * @param result Resultado a serializar.
 * @return Nombre textual del resultado.
 */
const char* ship_step_result_to_string(
    ship_step_result_t result
) {
    switch (result) {
        case SHIP_STEP_NO_ACTION:
            return "NO_ACTION";

        case SHIP_STEP_MOVED:
            return "MOVED";

        case SHIP_STEP_BLOCKED:
            return "BLOCKED";

        case SHIP_STEP_EXITED:
            return "EXITED";

        case SHIP_STEP_DONE:
            return "DONE";

        case SHIP_STEP_PREEMPT_REQUESTED:
            return "PREEMPT_REQUESTED";

        case SHIP_STEP_ERROR:
        default:
            return "ERROR";
    }
}