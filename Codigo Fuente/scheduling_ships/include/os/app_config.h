#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include "os/ship_scheduler.h"
#include "os/ship.h"
#include "os/flow_control.h"

/**
 * @file app_config.h
 * @brief Configuración "tipo init" del experimento.
 *
 * @details
 * Este archivo define las estructuras de configuración que el usuario debe
 * editar para cambiar parámetros SIN tocar la lógica del programa.
 *
 * Se modela:
 * - Parámetros globales del experimento (largo de canal, delay por tick).
 * - Política del scheduler y su configuración (ej: quantum RR).
 * - Lista de barcos con sus parámetros (dirección, prioridad, velocidad, arribo,
 *   deadline, y opcionalmente WCET/period para EDF).
 */

// Límites solicitados por el curso/profesor
#define APP_MAX_SHIPS_PER_DIR 20
#define APP_MAX_TOTAL_SHIPS 40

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

// Construye una configuración efectiva aplicando defaults cuando el usuario
// ingresa parámetros inválidos.
void app_config_get_effective(app_config_t* out);

#endif

