/**
 * @file ship.h
 * @brief Declaraciones y estructuras para la gestión de barcos en el sistema.
 */

#ifndef OS_SHIP_H
#define OS_SHIP_H

#include "ul_thread.h"

#define SHIP_INVALID_POSITION (-1)

/**
 * @brief Direcciones posibles de un barco.
 */
typedef enum {
    SHIP_DIRECTION_LTR = -1, /**< De izquierda a derecha. */
    SHIP_DIRECTION_NONE = 0, /**< Sin dirección asignada. */
    SHIP_DIRECTION_RTL = 1 /**< De derecha a izquierda. */
} ship_direction_t;

/**
 * @brief Estados posibles de un barco.
 */
typedef enum {
    SHIP_NOT_ARRIVED = 0, /**< El barco no ha llegado. */
    SHIP_READY, /**< El barco está listo para entrar al canal. */
    SHIP_IN_CANAL, /**< El barco está dentro del canal. */
    SHIP_BLOCKED_BY_POSITION, /**< El barco está bloqueado por una posición ocupada. */
    SHIP_PREEMPTED, /**< El barco fue preemptado. */
    SHIP_DONE /**< El barco completó su recorrido. */
} ship_state_t;

/**
 * @brief Especificaciones de un barco.
 */
typedef struct {
    ship_direction_t direction; /**< Dirección del barco. */

    int priority; /**< Prioridad del barco. */

    /**
     * Multiplicador asignado al crear el barco.
     * Se escoge pseudoaleatoriamente según priority.
     */
    int speed_multiplier;

    /**
     * Velocidad efectiva:
     *   speed = canal.speed * speed_multiplier
     */
    int speed;

    int arrival_time_ticks; /**< Tiempo de llegada en ticks. */
    int deadline_ticks; /**< Tiempo límite para completar el recorrido. */
    int wcet_ticks; /**< Tiempo de ejecución peor caso en ticks. */
    int period_ticks; /**< Período en ticks. */
} ship_spec_t;

/**
 * @brief Representa un barco en el sistema.
 */
typedef struct ship {
    int id; /**< Identificador único del barco. */

    ship_spec_t spec; /**< Especificaciones del barco. */
    ul_thread_t thread; /**< Hilo asociado al barco. */

    ship_state_t state; /**< Estado actual del barco. */

    int position_index; /**< Índice de la posición actual en el canal. */
    int waiting_for_position; /**< Índice de la posición que el barco está esperando. */
    int saved_position_index; /**< Índice de posición guardado temporalmente. */

    int moves_budget; /**< Presupuesto de movimientos restantes. */
    int preempt_requested; /**< Indica si se solicitó la preempción del barco. */

    int entered_tick; /**< Tick en el que el barco entró al canal. */
    int finished_tick; /**< Tick en el que el barco completó su recorrido. */

    int movements_done; /**< Número de movimientos realizados. */
    int blocked_ticks; /**< Número de ticks bloqueado. */
    int waiting_ticks; /**< Número de ticks esperando. */
} ship_t;

/* FUNCIONES */

/**
 * @brief Valida las especificaciones de un barco.
 *
 * @param spec Puntero a las especificaciones del barco a validar.
 * @return int 0 si las especificaciones son válidas, un valor negativo en caso contrario.
 */
int ship_spec_validate(const ship_spec_t* spec);

/**
 * @brief Inicializa un barco a partir de sus especificaciones.
 *
 * @param ship Puntero al barco a inicializar.
 * @param spec Puntero a las especificaciones del barco.
 * @param generated_id Identificador único generado para el barco.
 * @return int 0 si la inicialización fue exitosa, un valor negativo en caso de error.
 */
int ship_init_from_spec(
    ship_t* ship,
    const ship_spec_t* spec,
    int generated_id
);

/**
 * @brief Reinicia el estado de ejecución de un barco.
 *
 * @param ship Puntero al barco a reiniciar.
 */
void ship_reset_runtime_state(ship_t* ship);

/**
 * @brief Verifica si un barco ha completado su recorrido.
 *
 * @param ship Puntero al barco a verificar.
 * @return int 1 si el barco ha terminado, 0 en caso contrario.
 */
int ship_is_done(const ship_t* ship);

/**
 * @brief Verifica si un barco está listo para entrar al canal.
 *
 * @param ship Puntero al barco a verificar.
 * @return int 1 si el barco está listo, 0 en caso contrario.
 */
int ship_is_ready(const ship_t* ship);

/**
 * @brief Verifica si un barco está dentro del canal.
 *
 * @param ship Puntero al barco a verificar.
 * @return int 1 si el barco está dentro del canal, 0 en caso contrario.
 */
int ship_is_inside_canal(const ship_t* ship);

/**
 * @brief Verifica si un barco está bloqueado.
 *
 * @param ship Puntero al barco a verificar.
 * @return int 1 si el barco está bloqueado, 0 en caso contrario.
 */
int ship_is_blocked(const ship_t* ship);

/**
 * @brief Obtiene el delta de dirección de un barco.
 *
 * @param direction Dirección del barco.
 * @return int Delta de dirección correspondiente.
 */
int ship_direction_delta(ship_direction_t direction);

/**
 * @brief Verifica si la dirección de un barco es de izquierda a derecha.
 *
 * @param direction Dirección del barco.
 * @return int 1 si la dirección es de izquierda a derecha, 0 en caso contrario.
 */
int ship_direction_is_ltr(ship_direction_t direction);

/**
 * @brief Verifica si la dirección de un barco es de derecha a izquierda.
 *
 * @param direction Dirección del barco.
 * @return int 1 si la dirección es de derecha a izquierda, 0 en caso contrario.
 */
int ship_direction_is_rtl(ship_direction_t direction);

/**
 * @brief Calcula la posición de entrada al canal para un barco.
 *
 * @param direction Dirección del barco.
 * @param canal_position_count Número de posiciones en el canal.
 * @return int Índice de la posición de entrada.
 */
int ship_entry_position(
    ship_direction_t direction,
    int canal_position_count
);

/**
 * @brief Calcula la siguiente posición de un barco en el canal.
 *
 * @param ship Puntero al barco.
 * @return int Índice de la siguiente posición.
 */
int ship_next_position(const ship_t* ship);

/**
 * @brief Verifica si una posición está fuera del canal.
 *
 * @param direction Dirección del barco.
 * @param position Índice de la posición a verificar.
 * @param canal_position_count Número de posiciones en el canal.
 * @return int 1 si la posición está fuera del canal, 0 en caso contrario.
 */
int ship_position_is_outside(
    ship_direction_t direction,
    int position,
    int canal_position_count
);

/**
 * @brief Prepara un barco para el siguiente tick.
 *
 * @param ship Puntero al barco a preparar.
 */
void ship_prepare_for_tick(ship_t* ship);

/**
 * @brief Marca un barco como listo para entrar al canal.
 *
 * @param ship Puntero al barco a marcar.
 */
void ship_mark_ready(ship_t* ship);

/**
 * @brief Marca un barco como dentro del canal.
 *
 * @param ship Puntero al barco a marcar.
 */
void ship_mark_in_canal(ship_t* ship);

/**
 * @brief Marca un barco como bloqueado.
 *
 * @param ship Puntero al barco a marcar.
 * @param waiting_for_position Índice de la posición que el barco está esperando.
 */
void ship_mark_blocked(ship_t* ship, int waiting_for_position);

/**
 * @brief Marca un barco como preemptado.
 *
 * @param ship Puntero al barco a marcar.
 */
void ship_mark_preempted(ship_t* ship);

/**
 * @brief Marca un barco como completado.
 *
 * @param ship Puntero al barco a marcar.
 * @param current_tick Tick actual.
 */
void ship_mark_done(ship_t* ship, int current_tick);

/**
 * @brief Establece la posición de un barco en el canal.
 *
 * @param ship Puntero al barco.
 * @param position Índice de la posición a establecer.
 */
void ship_set_position(ship_t* ship, int position);

/**
 * @brief Limpia la posición de un barco en el canal.
 *
 * @param ship Puntero al barco.
 */
void ship_clear_position(ship_t* ship);

/**
 * @brief Registra un movimiento exitoso de un barco.
 *
 * @param ship Puntero al barco.
 */
void ship_register_successful_move(ship_t* ship);

/**
 * @brief Convierte una dirección de barco a su representación en cadena.
 *
 * @param direction Dirección del barco.
 * @return const char* Representación en cadena de la dirección.
 */
const char* ship_direction_to_string(ship_direction_t direction);

/**
 * @brief Convierte un estado de barco a su representación en cadena.
 *
 * @param state Estado del barco.
 * @return const char* Representación en cadena del estado.
 */
const char* ship_state_to_string(ship_state_t state);

#endif