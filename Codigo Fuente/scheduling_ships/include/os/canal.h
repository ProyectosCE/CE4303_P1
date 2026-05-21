/**
 * @file canal.h
 * @brief Declaraciones y estructuras para la gestión del canal y los barcos activos.
 */

#ifndef OS_CANAL_H
#define OS_CANAL_H

#include "os/ship.h"

/**
 * @brief Resultados posibles de un movimiento en el canal.
 */
typedef enum {
    CANAL_MOVE_NO_ACTION = 0, /**< No se realizó ninguna acción. */
    CANAL_MOVE_MOVED, /**< El barco se movió exitosamente. */
    CANAL_MOVE_BLOCKED, /**< El barco está bloqueado y no puede moverse. */
    CANAL_MOVE_EXITED, /**< El barco salió del canal. */
    CANAL_MOVE_DONE, /**< El barco completó su movimiento. */
    CANAL_MOVE_ERROR /**< Ocurrió un error durante el movimiento. */
} canal_move_result_t;

/**
 * @brief Representa una posición en el canal.
 */
typedef struct {
    ship_t* occupied_by; /**< Barco que ocupa esta posición, si existe. */
} canal_position_t;

/**
 * @brief Representa el estado del canal.
 */
typedef struct {
    canal_position_t* positions; /**< Lista de posiciones en el canal. */
    int position_count; /**< Número total de posiciones en el canal. */

    ship_t** active_ships; /**< Lista de barcos activos en el canal. */
    int max_active_ships; /**< Máximo número de barcos activos permitidos. */
    int active_count; /**< Número actual de barcos activos. */

    ship_direction_t active_direction; /**< Dirección activa del flujo en el canal. */
} canal_t;

/**
 * @brief Inicializa el canal con las configuraciones especificadas.
 *
 * @param canal Puntero a la estructura del canal a inicializar.
 * @param position_count Número de posiciones en el canal.
 * @param max_active_ships Máximo número de barcos activos permitidos.
 * @return int 0 si la inicialización fue exitosa, un valor negativo en caso de error.
 */
int canal_init(
    canal_t* canal,
    int position_count,
    int max_active_ships
);

/**
 * @brief Libera los recursos asociados al canal.
 *
 * @param canal Puntero a la estructura del canal a destruir.
 */
void canal_destroy(canal_t* canal);

/**
 * @brief Verifica si el canal está vacío.
 *
 * @param canal Puntero al canal a verificar.
 * @return int 1 si el canal está vacío, 0 en caso contrario.
 */
int canal_is_empty(const canal_t* canal);

/**
 * @brief Verifica si el canal está lleno.
 *
 * @param canal Puntero al canal a verificar.
 * @return int 1 si el canal está lleno, 0 en caso contrario.
 */
int canal_is_full(const canal_t* canal);

/**
 * @brief Verifica si una posición en el canal es válida.
 *
 * @param canal Puntero al canal.
 * @param position Índice de la posición a verificar.
 * @return int 1 si la posición es válida, 0 en caso contrario.
 */
int canal_is_valid_position(
    const canal_t* canal,
    int position
);

/**
 * @brief Verifica si una posición en el canal está libre.
 *
 * @param canal Puntero al canal.
 * @param position Índice de la posición a verificar.
 * @return int 1 si la posición está libre, 0 en caso contrario.
 */
int canal_is_position_free(
    const canal_t* canal,
    int position
);

/**
 * @brief Obtiene la posición de entrada al canal para una dirección específica.
 *
 * @param canal Puntero al canal.
 * @param direction Dirección del flujo.
 * @return int Índice de la posición de entrada.
 */
int canal_get_entry_position(
    const canal_t* canal,
    ship_direction_t direction
);

/**
 * @brief Verifica si un barco puede ser admitido en el canal.
 *
 * @param canal Puntero al canal.
 * @param ship Puntero al barco a verificar.
 * @return int 1 si el barco puede ser admitido, 0 en caso contrario.
 */
int canal_can_admit(
    const canal_t* canal,
    const ship_t* ship
);

/**
 * @brief Admite un barco en el canal.
 *
 * @param canal Puntero al canal.
 * @param ship Puntero al barco a admitir.
 * @param current_tick Tick actual.
 * @return int 0 si el barco fue admitido exitosamente, un valor negativo en caso de error.
 */
int canal_admit_ship(
    canal_t* canal,
    ship_t* ship,
    int current_tick
);

/**
 * @brief Elimina un barco del canal.
 *
 * @param canal Puntero al canal.
 * @param ship Puntero al barco a eliminar.
 * @return int 0 si el barco fue eliminado exitosamente, un valor negativo en caso de error.
 */
int canal_remove_ship(
    canal_t* canal,
    ship_t* ship
);

/**
 * @brief Finaliza el paso de un barco por el canal.
 *
 * @param canal Puntero al canal.
 * @param ship Puntero al barco.
 * @param current_tick Tick actual.
 * @return int 0 si el barco finalizó exitosamente, un valor negativo en caso de error.
 */
int canal_finish_ship(
    canal_t* canal,
    ship_t* ship,
    int current_tick
);

/**
 * @brief Preempta un barco en el canal.
 *
 * @param canal Puntero al canal.
 * @param ship Puntero al barco a preemptar.
 * @return int 0 si la operación fue exitosa, un valor negativo en caso de error.
 */
int canal_preempt_ship(
    canal_t* canal,
    ship_t* ship
);

/**
 * @brief Intenta mover un barco una posición en el canal.
 *
 * @param canal Puntero al canal.
 * @param ship Puntero al barco a mover.
 * @param current_tick Tick actual.
 * @return canal_move_result_t Resultado del intento de movimiento.
 */
canal_move_result_t canal_try_move_ship_one_position(
    canal_t* canal,
    ship_t* ship,
    int current_tick
);

/**
 * @brief Despierta barcos bloqueados esperando una posición específica.
 *
 * @param canal Puntero al canal.
 * @param released_position Índice de la posición liberada.
 */
void canal_wake_blocked_ships_waiting_for_position(
    canal_t* canal,
    int released_position
);

/**
 * @brief Actualiza la dirección activa del canal si está vacío.
 *
 * @param canal Puntero al canal.
 */
void canal_update_active_direction_if_empty(canal_t* canal);

#endif