typedef struct {
	int id;
	ship_direction_t direction;

	int priority;
	int speed;

	// "Release" o arribo de la tarea (en ticks)
	int arrival_time_ticks;

	// Deadline relativo (en ticks). En EDF se convierte a deadline absoluto al liberar.
	int deadline_ticks;

	// Parámetros opcionales de tiempo real para EDF.
	// Si se dejan en 0 o negativo, se derivan de los defaults del PCB.
	int wcet_ticks;
	int period_ticks;
} app_ship_config_t;
typedef struct {
    flow_policy_t flow_policy;
    int fairness_w;
    int sign_interval_ticks;
} app_flow_config_t;
typedef struct {
    int canal_length;
    int tick_delay_ms;

    // Política del scheduler
    sched_policy_t policy;

    // Configuración de scheduler
    scheduler_config_t scheduler;

    // Configuración de flujo del canal
    app_flow_config_t flow;

    int ship_count;
    app_ship_config_t ships[APP_MAX_TOTAL_SHIPS];
} app_config_t;

/**
 * @file app_config.h
 * @brief Configuración "tipo init" del experimento.
 *
 * Este archivo define las estructuras de configuración que el usuario debe editar para cambiar parámetros
 * SIN tocar la lógica del programa. Modela parámetros globales, política del scheduler y lista de barcos.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include "os/ship_scheduler.h"
#include "os/ship.h"
#include "os/flow_control.h"

/**
 * @def APP_MAX_SHIPS_PER_DIR
 * @brief Máximo número de barcos por dirección permitido en la configuración.
 */
#define APP_MAX_SHIPS_PER_DIR 20

/**
 * @def APP_MAX_TOTAL_SHIPS
 * @brief Máximo número total de barcos permitido en la configuración.
 */
#define APP_MAX_TOTAL_SHIPS 40

/**
 * @struct app_ship_config_t
 * @brief Configuración individual de un barco para el experimento.
 *
 * Incluye parámetros de dirección, prioridad, velocidad, tiempos de arribo y deadline,
 * y parámetros opcionales para políticas de tiempo real (EDF).
 */
typedef struct {
    int id;                        /**< Identificador único del barco. */
    ship_direction_t direction;    /**< Dirección del barco. */
    int priority;                  /**< Prioridad asignada al barco. */
    int speed;                     /**< Velocidad del barco. */
    int arrival_time_ticks;        /**< Tiempo de arribo (release) en ticks. */
    int deadline_ticks;            /**< Deadline relativo en ticks. */
    int wcet_ticks;                /**< Tiempo de ejecución máximo (opcional, EDF). */
    int period_ticks;              /**< Periodo de la tarea (opcional, EDF). */
} app_ship_config_t;

/**
 * @struct app_flow_config_t
 * @brief Configuración de la política de flujo del canal.
 */
typedef struct {
    flow_policy_t flow_policy;     /**< Política de flujo seleccionada. */
    int fairness_w;                /**< Parámetro de equidad (si aplica). */
    int sign_interval_ticks;       /**< Intervalo de cambio de letrero (si aplica). */
} app_flow_config_t;

/**
 * @struct app_config_t
 * @brief Configuración global del experimento.
 *
 * Incluye parámetros globales, política y configuración del scheduler, configuración de flujo y lista de barcos.
 */
typedef struct {
    int canal_length;                  /**< Largo del canal en celdas. */
    int tick_delay_ms;                 /**< Delay por tick en milisegundos. */
    sched_policy_t policy;             /**< Política de planificación (scheduler). */
    scheduler_config_t scheduler;      /**< Configuración específica del scheduler. */
    app_flow_config_t flow;            /**< Configuración de flujo del canal. */
    int ship_count;                    /**< Cantidad de barcos definidos. */
    app_ship_config_t ships[APP_MAX_TOTAL_SHIPS]; /**< Lista de barcos. */
} app_config_t;

/**
 * @brief Construye una configuración efectiva aplicando valores por defecto cuando el usuario
 * ingresa parámetros inválidos.
 *
 * @param out Puntero a la estructura de configuración a llenar.
 */
void app_config_get_effective(app_config_t* out);

#endif

