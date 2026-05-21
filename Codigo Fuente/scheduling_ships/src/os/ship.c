/**
 * @file ship.c
 * @brief Modelo de datos y transiciones de estado para un barco.
 *
 * Este modulo concentra la validacion de especificaciones, la inicializacion de
 * la instancia de barco y los cambios de estado que ocurren a lo largo de la
 * simulacion.
 */

#include "os/ship.h"

/**
 * @brief Verifica si una direccion del barco es valida.
 * @param direction Direccion a evaluar.
 * @return 1 si la direccion es LTR o RTL.
 */
static int ship_direction_is_valid(ship_direction_t direction) {
    return (
        direction == SHIP_DIRECTION_LTR ||
        direction == SHIP_DIRECTION_RTL
    );
}

/**
 * @brief Valida la especificacion de un barco antes de instanciarlo.
 * @param spec Especificacion a verificar.
 * @return 1 si todos los campos obligatorios son validos.
 */
int ship_spec_validate(const ship_spec_t* spec) {
    if (spec == 0) return 0;

    /*
     * Solo hay 3 prioridades válidas.
     */
    if (spec->priority < 1 || spec->priority > 3) return 0;

    if (spec->speed_multiplier <= 0) return 0;


    if (!ship_direction_is_valid(spec->direction)) return 0;
    if (spec->speed <= 0) return 0;
    if (spec->wcet_ticks <= 0) return 0;
    if (spec->arrival_time_ticks < 0) return 0;
    if (spec->deadline_ticks < 0) return 0;
    if (spec->period_ticks < 0) return 0;

    return 1;
}

/**
 * @brief Inicializa un barco a partir de su especificacion.
 * @param ship Barco de salida.
 * @param spec Especificacion origen.
 * @param generated_id Identificador asignado por el scheduler.
 * @return 1 si el barco pudo inicializarse correctamente.
 */
int ship_init_from_spec(
    ship_t* ship,
    const ship_spec_t* spec,
    int generated_id
) {
    if (ship == 0 || spec == 0) return 0;
    if (generated_id <= 0) return 0;
    if (!ship_spec_validate(spec)) return 0;

    ship->id = generated_id;
    ship->spec = *spec;

    ship->state = SHIP_NOT_ARRIVED;

    ship->position_index = SHIP_INVALID_POSITION;
    ship->waiting_for_position = SHIP_INVALID_POSITION;
    ship->saved_position_index = SHIP_INVALID_POSITION;

    ship->moves_budget = 0;
    ship->preempt_requested = 0;

    ship->entered_tick = -1;
    ship->finished_tick = -1;

    ship->movements_done = 0;
    ship->blocked_ticks = 0;
    ship->waiting_ticks = 0;

    ul_thread_init(
        &ship->thread,
        generated_id,
        spec->priority,
        spec->wcet_ticks
    );

    ship->thread.arrival_time = spec->arrival_time_ticks;
    ship->thread.deadline = spec->deadline_ticks;
    ship->thread.wcet_ticks = spec->wcet_ticks;
    ship->thread.period_ticks = spec->period_ticks;
    ship->thread.abs_deadline =
        spec->arrival_time_ticks + spec->deadline_ticks;

    ship->thread.user_data = ship;

    ul_thread_set_state(&ship->thread, UL_THREAD_WAITING);

    return 1;
}

/**
 * @brief Reinicia el estado de ejecucion del barco sin cambiar la especificacion.
 * @param ship Barco a reiniciar.
 */
void ship_reset_runtime_state(ship_t* ship) {
    if (ship == 0) return;

    ship->state = SHIP_NOT_ARRIVED;

    ship->position_index = SHIP_INVALID_POSITION;
    ship->waiting_for_position = SHIP_INVALID_POSITION;
    ship->saved_position_index = SHIP_INVALID_POSITION;

    ship->moves_budget = 0;
    ship->preempt_requested = 0;

    ship->entered_tick = -1;
    ship->finished_tick = -1;

    ship->movements_done = 0;
    ship->blocked_ticks = 0;
    ship->waiting_ticks = 0;

    ship->thread.remaining_time = ship->thread.service_time;
    ship->thread.quantum = 0;

    ul_thread_set_state(&ship->thread, UL_THREAD_WAITING);
}

/**
 * @brief Indica si el barco ya termino su trabajo.
 * @param ship Barco a consultar.
 * @return 1 si el barco esta terminado.
 */
int ship_is_done(const ship_t* ship) {
    if (ship == 0) return 0;

    return (
        ship->state == SHIP_DONE ||
        ship->thread.state == UL_THREAD_DONE
    );
}

/**
 * @brief Indica si el barco esta listo para ser admitido.
 * @param ship Barco a consultar.
 * @return 1 si el barco esta en estado READY.
 */
int ship_is_ready(const ship_t* ship) {
    if (ship == 0) return 0;

    return ship->state == SHIP_READY;
}

/**
 * @brief Indica si el barco se encuentra dentro del canal.
 * @param ship Barco a consultar.
 * @return 1 si esta en el canal o bloqueado por posicion.
 */
int ship_is_inside_canal(const ship_t* ship) {
    if (ship == 0) return 0;

    return (
        ship->state == SHIP_IN_CANAL ||
        ship->state == SHIP_BLOCKED_BY_POSITION
    );
}

/**
 * @brief Indica si el barco esta bloqueado por una posicion ocupada.
 * @param ship Barco a consultar.
 * @return 1 si el barco esta en espera por posicion.
 */
int ship_is_blocked(const ship_t* ship) {
    if (ship == 0) return 0;

    return ship->state == SHIP_BLOCKED_BY_POSITION;
}

/**
 * @brief Devuelve el desplazamiento asociado a una direccion del canal.
 * @param direction Direccion del barco.
 * @return -1 para LTR, 1 para RTL, 0 para direcciones no validas.
 */
int ship_direction_delta(ship_direction_t direction) {
    if (direction == SHIP_DIRECTION_LTR) return -1;
    if (direction == SHIP_DIRECTION_RTL) return 1;

    return 0;
}

/**
 * @brief Indica si la direccion corresponde a izquierda a derecha.
 * @param direction Direccion a consultar.
 * @return 1 si la direccion es LTR.
 */
int ship_direction_is_ltr(ship_direction_t direction) {
    return direction == SHIP_DIRECTION_LTR;
}

/**
 * @brief Indica si la direccion corresponde a derecha a izquierda.
 * @param direction Direccion a consultar.
 * @return 1 si la direccion es RTL.
 */
int ship_direction_is_rtl(ship_direction_t direction) {
    return direction == SHIP_DIRECTION_RTL;
}

/**
 * @brief Calcula la posicion de entrada segun direccion y longitud del canal.
 * @param direction Direccion del barco.
 * @param canal_position_count Cantidad de posiciones del canal.
 * @return Posicion de ingreso o SHIP_INVALID_POSITION si no aplica.
 */
int ship_entry_position(
    ship_direction_t direction,
    int canal_position_count
) {
    if (canal_position_count <= 0) {
        return SHIP_INVALID_POSITION;
    }

    if (direction == SHIP_DIRECTION_LTR) {
        return canal_position_count - 1;
    }

    if (direction == SHIP_DIRECTION_RTL) {
        return 0;
    }

    return SHIP_INVALID_POSITION;
}

/**
 * @brief Calcula la siguiente posicion prevista para el barco.
 * @param ship Barco a consultar.
 * @return Proxima posicion o SHIP_INVALID_POSITION si no puede calcularse.
 */
int ship_next_position(const ship_t* ship) {
    if (ship == 0) return SHIP_INVALID_POSITION;

    if (ship->position_index == SHIP_INVALID_POSITION) {
        return SHIP_INVALID_POSITION;
    }

    return ship->position_index + ship_direction_delta(ship->spec.direction);
}

/**
 * @brief Indica si una posicion ya quedo fuera de los limites del canal.
 * @param direction Direccion del barco.
 * @param position Posicion actual.
 * @param canal_position_count Cantidad de posiciones del canal.
 * @return 1 si la posicion quedo fuera del canal.
 */
int ship_position_is_outside(
    ship_direction_t direction,
    int position,
    int canal_position_count
) {
    if (canal_position_count <= 0) return 1;

    if (direction == SHIP_DIRECTION_LTR) {
        return position < 0;
    }

    if (direction == SHIP_DIRECTION_RTL) {
        return position >= canal_position_count;
    }

    return 1;
}

/**
 * @brief Prepara el presupuesto de movimientos que el barco puede usar en el tick.
 * @param ship Barco a preparar.
 */
void ship_prepare_for_tick(ship_t* ship) {
    if (ship == 0) return;

    if (ship_is_inside_canal(ship) && !ship_is_done(ship)) {
        ship->moves_budget = ship->spec.speed;
    } else {
        ship->moves_budget = 0;
    }
}

/**
 * @brief Marca el barco como listo para ser programado.
 * @param ship Barco a actualizar.
 */
void ship_mark_ready(ship_t* ship) {
    if (ship == 0) return;

    ship->state = SHIP_READY;

    ship->position_index = SHIP_INVALID_POSITION;
    ship->waiting_for_position = SHIP_INVALID_POSITION;
    ship->moves_budget = 0;
    ship->preempt_requested = 0;

    ul_thread_set_state(&ship->thread, UL_THREAD_READY);
}

/**
 * @brief Marca el barco como actualmente dentro del canal.
 * @param ship Barco a actualizar.
 */
void ship_mark_in_canal(ship_t* ship) {
    if (ship == 0) return;

    ship->state = SHIP_IN_CANAL;
    ship->waiting_for_position = SHIP_INVALID_POSITION;
    ship->saved_position_index = SHIP_INVALID_POSITION;

    ul_thread_set_state(&ship->thread, UL_THREAD_RUNNING);
}

/**
 * @brief Marca el barco como bloqueado por una posicion ocupada.
 * @param ship Barco a actualizar.
 * @param waiting_for_position Posicion que le impide avanzar.
 */
void ship_mark_blocked(ship_t* ship, int waiting_for_position) {
    if (ship == 0) return;

    ship->state = SHIP_BLOCKED_BY_POSITION;
    ship->waiting_for_position = waiting_for_position;
    ship->moves_budget = 0;
    ship->blocked_ticks++;

    ul_thread_set_state(&ship->thread, UL_THREAD_WAITING);
}

/**
 * @brief Marca el barco como preemptado y lo deja listo para reingresar.
 * @param ship Barco a actualizar.
 */
void ship_mark_preempted(ship_t* ship) {
    if (ship == 0) return;

    ship->state = SHIP_PREEMPTED;

    ship->position_index = SHIP_INVALID_POSITION;
    ship->waiting_for_position = SHIP_INVALID_POSITION;
    ship->moves_budget = 0;
    ship->preempt_requested = 0;

    ul_thread_set_state(&ship->thread, UL_THREAD_READY);
}

/**
 * @brief Marca el barco como finalizado.
 * @param ship Barco a actualizar.
 * @param current_tick Tick en el que se termino.
 */
void ship_mark_done(ship_t* ship, int current_tick) {
    if (ship == 0) return;

    ship->state = SHIP_DONE;

    ship->position_index = SHIP_INVALID_POSITION;
    ship->waiting_for_position = SHIP_INVALID_POSITION;
    ship->saved_position_index = SHIP_INVALID_POSITION;
    ship->moves_budget = 0;
    ship->preempt_requested = 0;

    ship->finished_tick = current_tick;

    ul_thread_set_state(&ship->thread, UL_THREAD_DONE);
}

/**
 * @brief Asigna una posicion fisica al barco.
 * @param ship Barco a actualizar.
 * @param position Posicion fisica del canal.
 */
void ship_set_position(ship_t* ship, int position) {
    if (ship == 0) return;

    ship->position_index = position;
}

/**
 * @brief Limpia la posicion fisica almacenada en el barco.
 * @param ship Barco a actualizar.
 */
void ship_clear_position(ship_t* ship) {
    if (ship == 0) return;

    ship->position_index = SHIP_INVALID_POSITION;
}

/**
 * @brief Registra un movimiento exitoso y actualiza contadores internos.
 * @param ship Barco que avanzo.
 */
void ship_register_successful_move(ship_t* ship) {
    if (ship == 0) return;

    if (ship->moves_budget > 0) {
        ship->moves_budget--;
    }

    if (ship->thread.remaining_time > 0) {
        ship->thread.remaining_time--;
    }

    /* if (ship->thread.quantum > 0) {
        ship->thread.quantum--;
    } */

    ship->movements_done++;
}

/**
 * @brief Convierte una direccion del barco a texto.
 * @param direction Direccion a serializar.
 * @return Texto representativo de la direccion.
 */
const char* ship_direction_to_string(ship_direction_t direction) {
    switch (direction) {
        case SHIP_DIRECTION_LTR:
            return "LtR";

        case SHIP_DIRECTION_RTL:
            return "RtL";

        case SHIP_DIRECTION_NONE:
        default:
            return "NONE";
    }
}

/**
 * @brief Convierte un estado del barco a texto.
 * @param state Estado a serializar.
 * @return Texto representativo del estado.
 */
const char* ship_state_to_string(ship_state_t state) {
    switch (state) {
        case SHIP_NOT_ARRIVED:
            return "NOT_ARRIVED";

        case SHIP_READY:
            return "READY";

        case SHIP_IN_CANAL:
            return "IN_CANAL";

        case SHIP_BLOCKED_BY_POSITION:
            return "BLOCKED_BY_POSITION";

        case SHIP_PREEMPTED:
            return "PREEMPTED";

        case SHIP_DONE:
            return "DONE";

        default:
            return "UNKNOWN";
    }
}