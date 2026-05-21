/**
 * @file flow_control.h
 * @brief Declaraciones y estructuras para el control de flujo en el canal.
 */

#ifndef OS_FLOW_CONTROL_H
#define OS_FLOW_CONTROL_H

#include "os/ship.h"

/**
 * @brief Políticas de control de flujo.
 */
typedef enum {
    FLOW_TICO = 0, /**< Política TICO. */
    FLOW_EQUIDAD, /**< Política de equidad. */
    FLOW_LETRERO_TIEMPO /**< Política basada en tiempo de letrero. */
} flow_policy_t;

/**
 * @brief Estados de la compuerta de flujo.
 */
typedef enum {
    FLOW_GATE_OPEN = 0, /**< Compuerta abierta. */
    FLOW_GATE_DRAINING /**< Compuerta en proceso de drenaje. */
} flow_gate_state_t;

/**
 * @brief Contexto del control de flujo.
 */
typedef struct {
    int current_tick; /**< Tick actual. */

    ship_direction_t canal_active_direction; /**< Dirección activa en el canal. */
    int canal_active_count; /**< Número de barcos activos en el canal. */

    int ready_ltr_count; /**< Barcos listos para ir de izquierda a derecha. */
    int ready_rtl_count; /**< Barcos listos para ir de derecha a izquierda. */

    const ship_t* ready_ltr_front; /**< Primer barco listo para ir de izquierda a derecha. */
    const ship_t* ready_rtl_front; /**< Primer barco listo para ir de derecha a izquierda. */
} flow_control_context_t;

/**
 * @brief Configuración del control de flujo.
 */
typedef struct {
    flow_policy_t policy; /**< Política de control de flujo. */

    ship_direction_t flow_direction; /**< Dirección actual del flujo. */
    ship_direction_t last_direction; /**< Última dirección utilizada. */
    ship_direction_t allowed_direction; /**< Dirección permitida actualmente. */

    flow_gate_state_t gate_state; /**< Estado de la compuerta de flujo. */

    int equidad_w; /**< Parámetro de equidad. */
    int equidad_admitted_count; /**< Contador de barcos admitidos bajo equidad. */

    int letrero_window_ticks; /**< Ventana de tiempo para el letrero. */
    int letrero_remaining_ticks; /**< Ticks restantes para el letrero. */
} flow_control_t;

/**
 * @brief Inicializa el control de flujo con las configuraciones especificadas.
 *
 * @param flow Puntero a la estructura de control de flujo a inicializar.
 * @param policy Política de control de flujo.
 * @param equidad_w Parámetro de equidad.
 * @param letrero_time_ticks Tiempo de letrero en ticks.
 * @param initial_direction Dirección inicial del flujo.
 * @return int 0 si la inicialización fue exitosa, un valor negativo en caso de error.
 */
int flow_control_init(
    flow_control_t* flow,
    flow_policy_t policy,
    int equidad_w,
    int letrero_time_ticks,
    ship_direction_t initial_direction
);

/**
 * @brief Reinicia el estado del control de flujo.
 *
 * @param flow Puntero a la estructura de control de flujo a reiniciar.
 */
void flow_control_reset(
    flow_control_t* flow
);

/**
 * @brief Actualiza el estado del control de flujo basado en el contexto actual.
 *
 * @param flow Puntero a la estructura de control de flujo a actualizar.
 * @param ctx Contexto actual del control de flujo.
 */
void flow_control_update(
    flow_control_t* flow,
    const flow_control_context_t* ctx
);

/**
 * @brief Obtiene la dirección permitida actualmente para el flujo.
 *
 * @param flow Puntero a la estructura de control de flujo.
 * @return ship_direction_t Dirección permitida actualmente.
 */
ship_direction_t flow_control_get_allowed_direction(
    const flow_control_t* flow
);

/**
 * @brief Notifica que un barco ha sido admitido en el flujo.
 *
 * @param flow Puntero a la estructura de control de flujo.
 * @param direction Dirección del barco admitido.
 */
void flow_control_on_ship_admitted(
    flow_control_t* flow,
    ship_direction_t direction
);

/**
 * @brief Notifica que el canal está vacío.
 *
 * @param flow Puntero a la estructura de control de flujo.
 */
void flow_control_on_canal_empty(
    flow_control_t* flow
);

/**
 * @brief Cambia la dirección del flujo.
 *
 * @param flow Puntero a la estructura de control de flujo.
 */
void flow_control_switch_direction(
    flow_control_t* flow
);

/**
 * @brief Reinicia la ventana de tiempo del letrero.
 *
 * @param flow Puntero a la estructura de control de flujo.
 */
void flow_control_reset_window(
    flow_control_t* flow
);

/**
 * @brief Convierte una política de control de flujo a su representación en cadena.
 *
 * @param policy Política de control de flujo.
 * @return const char* Representación en cadena de la política.
 */
const char* flow_policy_to_string(flow_policy_t policy);

/**
 * @brief Convierte un estado de la compuerta de flujo a su representación en cadena.
 *
 * @param state Estado de la compuerta de flujo.
 * @return const char* Representación en cadena del estado.
 */
const char* flow_gate_state_to_string(flow_gate_state_t state);

#endif