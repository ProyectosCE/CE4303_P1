/**
 * @file app_config.h
 * @brief Definiciones y estructuras para la configuración de la aplicación.
 */

#ifndef OS_APP_CONFIG_H
#define OS_APP_CONFIG_H

#include "os/ship.h"
#include "os/flow_control.h"
#include "os/scheduler/scheduler_types.h"

/**
 * @brief Configuración de la simulación.
 */
typedef struct {
    int tick_duration_ms; /**< Duración de un tick en milisegundos. */
    int random_seed; /**< Semilla para la generación de números aleatorios. */
} simulation_config_t;

/**
 * @brief Configuración del canal.
 */
typedef struct {
    int position_count; /**< Número de posiciones en el canal. */
    int max_active_ships; /**< Máximo número de barcos activos en el canal. */

    /**
     * Velocidad base del canal.
     * Cada barco usa:
     *   effective_speed = canal.speed * ship.speed_multiplier
     */
    int speed;

    /**
     * Tiempo máximo permitido para cruzar el canal.
     * Es un deadline relativo global:
     *   ship.deadline_ticks = canal.max_crossing_time_ticks
     *   ship.abs_deadline = ship.arrival_time_ticks + ship.deadline_ticks
     */
    int max_crossing_time_ticks;
} canal_config_t;

/**
 * @brief Configuración del planificador.
 */
typedef struct {
    scheduler_kind_t type; /**< Tipo de planificador. */
    int rr_quantum_ticks; /**< Quantum de tiempo para Round Robin, en ticks. */
} scheduler_config_t;

/**
 * @brief Configuración del control de flujo.
 */
typedef struct {
    flow_policy_t policy; /**< Política de control de flujo. */
    int equidad_w; /**< Parámetro de equidad. */
    int letrero_time_ticks; /**< Tiempo de espera para el letrero, en ticks. */
    ship_direction_t initial_direction; /**< Dirección inicial del flujo. */
} flow_control_config_t;

/**
 * @brief Configuración completa de la aplicación.
 */
typedef struct {
    simulation_config_t simulation; /**< Configuración de la simulación. */
    canal_config_t canal; /**< Configuración del canal. */
    scheduler_config_t scheduler; /**< Configuración del planificador. */
    flow_control_config_t flow_control; /**< Configuración del control de flujo. */

    ship_spec_t* ships; /**< Lista de especificaciones de barcos. */
    int ship_count; /**< Número de barcos en la simulación. */
} app_config_t;

/**
 * @brief Inicializa la configuración con valores por defecto.
 *
 * @param config Puntero a la estructura de configuración a inicializar.
 */
void app_config_init_defaults(app_config_t* config);

/**
 * @brief Libera los recursos asociados a la configuración.
 *
 * @param config Puntero a la estructura de configuración a destruir.
 */
void app_config_destroy(app_config_t* config);

/**
 * @brief Valida la configuración de la aplicación.
 *
 * @param config Puntero a la estructura de configuración a validar.
 * @return int 0 si la configuración es válida, un valor negativo en caso contrario.
 */
int app_config_validate(const app_config_t* config);

#endif