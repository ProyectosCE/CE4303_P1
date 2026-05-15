typedef enum {
typedef struct {

/**
 * @file flow_control.h
 * @brief Políticas y control de flujo para el canal de barcos.
 *
 * Define las políticas de control de flujo y las funciones para gestionar el acceso y dirección de barcos en el canal.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef OS_FLOW_CONTROL_H
#define OS_FLOW_CONTROL_H

#include "os/ship.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @def FLOW_DIR_NONE
 * @brief Valor para indicar que no hay dirección activa en el canal.
 */
#define FLOW_DIR_NONE (-1)

/**
 * @enum flow_policy_t
 * @brief Políticas de control de flujo disponibles.
 */
typedef enum {
    modo_equidad = 0, /**< Política de equidad: alternancia controlada. */
    modo_letrero,     /**< Política de letrero: cambia por intervalo de tiempo. */
    modo_tico         /**< Política "tico": comportamiento especial. */
} flow_policy_t;

/**
 * @struct flow_control_t
 * @brief Estado y parámetros del control de flujo del canal.
 *
 * Incluye política activa, dirección, contadores y parámetros de configuración.
 */
typedef struct {
    flow_policy_t policy;           /**< Política de flujo activa. */
    int active_direction;           /**< Dirección actualmente permitida. */
    int last_direction;             /**< Última dirección permitida. */
    int ships_inside;               /**< Barcos actualmente dentro del canal. */
    int passed_left;                /**< Barcos aceptados desde la izquierda en el bloque actual. */
    int passed_right;               /**< Barcos aceptados desde la derecha en el bloque actual. */
    int max_consecutive_same_dir;   /**< Máximo de barcos consecutivos en la misma dirección (equidad). */
    int sign_interval_ticks;        /**< Intervalo de cambio de letrero (modo_letrero). */
    int last_sign_switch_tick;      /**< Último tick de cambio de letrero. */
} flow_control_t;

/**
 * @brief Inicializa el control de flujo con la política indicada.
 * @param fc Puntero al control de flujo.
 * @param policy Política de flujo a usar.
 */
void flow_control_init(
    flow_control_t* fc,
    flow_policy_t policy
);

/**
 * @brief Configura el modo de equidad.
 * @param fc Puntero al control de flujo.
 * @param max_consecutive_same_dir Máximo de barcos consecutivos en la misma dirección.
 */
void flow_control_configurar_modo_equidad(
    flow_control_t* fc,
    int max_consecutive_same_dir
);

/**
 * @brief Configura el modo letrero.
 * @param fc Puntero al control de flujo.
 * @param sign_interval_ticks Intervalo de cambio de letrero en ticks.
 * @param now_ticks Tick actual.
 */
void flow_control_configurar_modo_letrero(
    flow_control_t* fc,
    int sign_interval_ticks,
    int now_ticks
);

/**
 * @brief Indica si puede entrar un barco en la dirección dada.
 * @param fc Puntero al control de flujo.
 * @param dir Dirección del barco.
 * @return 1 si puede entrar, 0 si no.
 */
int flow_control_puede_entrar(
    const flow_control_t* fc,
    ship_direction_t dir
);

/**
 * @brief Notifica que un barco ha entrado al canal.
 * @param fc Puntero al control de flujo.
 * @param dir Dirección del barco.
 */
void flow_control_on_enter(
    flow_control_t* fc,
    ship_direction_t dir
);

/**
 * @brief Notifica que un barco ha salido del canal.
 * @param fc Puntero al control de flujo.
 * @param dir Dirección del barco.
 */
void flow_control_on_exit(
    flow_control_t* fc,
    ship_direction_t dir
);

/**
 * @brief Selecciona la dirección permitida según la política y barcos esperando.
 * @param fc Puntero al control de flujo.
 * @param left_waiting Barcos esperando a la izquierda.
 * @param right_waiting Barcos esperando a la derecha.
 * @param now_ticks Tick actual.
 * @return Dirección seleccionada.
 */
int flow_control_select_direction(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting,
    int now_ticks
);

/**
 * @brief Notifica que la dirección fue suspendida.
 * @param fc Puntero al control de flujo.
 * @param dir Dirección suspendida.
 */
void flow_control_on_suspend(
    flow_control_t* fc,
    ship_direction_t dir
);

/**
 * @brief Notifica que la dirección fue restaurada.
 * @param fc Puntero al control de flujo.
 * @param dir Dirección restaurada.
 */
void flow_control_on_restore(
    flow_control_t* fc,
    ship_direction_t dir
);

/**
 * @brief Obtiene la dirección activa actual.
 * @param fc Puntero al control de flujo.
 * @return Dirección activa.
 */
int flow_control_get_active_direction(
    const flow_control_t* fc
);

/**
 * @brief Obtiene la cantidad de barcos dentro del canal.
 * @param fc Puntero al control de flujo.
 * @return Número de barcos dentro.
 */
int flow_control_get_ships_inside(
    const flow_control_t* fc
);

#ifdef __cplusplus
}
#endif

#endif