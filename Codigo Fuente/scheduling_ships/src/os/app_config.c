/**
 * @file app_config.c
 * @brief Configuracion por defecto, liberacion y validacion de la aplicacion.
 *
 * Este modulo establece los valores iniciales del simulador y valida que la
 * configuracion cargada sea coherente antes de construir el scheduler.
 */

#include "os/app_config.h"

#include <stdlib.h>

/**
 * @brief Carga los valores por defecto de configuracion de la aplicacion.
 * @param config Configuracion a inicializar.
 */
void app_config_init_defaults(app_config_t* config) {
    if (config == 0) return;

    config->simulation.tick_duration_ms = 0;
    config->simulation.random_seed = 12345;

    config->canal.position_count = 128;
    config->canal.max_active_ships = 14;
    config->canal.speed = 5;

    /*
     * Deadline relativo global para EDF.
     * Si scheduler=EDF, este valor debe ser > 0.
     */
    config->canal.max_crossing_time_ticks = 40;

    config->scheduler.type = SCHEDULER_FCFS;
    config->scheduler.rr_quantum_ticks = 4;

    config->flow_control.policy = FLOW_TICO;
    config->flow_control.equidad_w = 5;
    config->flow_control.letrero_time_ticks = 10;
    config->flow_control.initial_direction = SHIP_DIRECTION_LTR;

    config->ships = 0;
    config->ship_count = 0;
}

/**
 * @brief Libera la memoria asociada a la configuracion cargada.
 * @param config Configuracion a limpiar.
 */
void app_config_destroy(app_config_t* config) {
    if (config == 0) return;

    if (config->ships != 0) {
        free(config->ships);
    }

    config->ships = 0;
    config->ship_count = 0;
}

/**
 * @brief Valida la consistencia general de la configuracion.
 * @param config Configuracion a verificar.
 * @return 1 si todos los campos requeridos son validos, 0 en caso contrario.
 */
int app_config_validate(const app_config_t* config) {
    if (config == 0) return 0;

    if (config->canal.position_count <= 0) return 0;
    if (config->canal.max_active_ships <= 0) return 0;
    if (config->canal.speed <= 0) return 0;

    if (
        config->canal.max_active_ships >
        config->canal.position_count
    ) {
        return 0;
    }

    if (
        config->scheduler.type != SCHEDULER_FCFS &&
        config->scheduler.type != SCHEDULER_PRIORITY &&
        config->scheduler.type != SCHEDULER_RR &&
        config->scheduler.type != SCHEDULER_SJF &&
        config->scheduler.type != SCHEDULER_SRTN &&
        config->scheduler.type != SCHEDULER_EDF
    ) {
        return 0;
    }

    if (
        config->scheduler.type == SCHEDULER_RR &&
        config->scheduler.rr_quantum_ticks <= 0
    ) {
        return 0;
    }

    if (
        config->scheduler.type == SCHEDULER_EDF &&
        config->canal.max_crossing_time_ticks <= 0
    ) {
        return 0;
    }

    if (
        config->flow_control.policy == FLOW_EQUIDAD &&
        config->flow_control.equidad_w <= 0
    ) {
        return 0;
    }

    if (
        config->flow_control.policy == FLOW_LETRERO_TIEMPO &&
        config->flow_control.letrero_time_ticks <= 0
    ) {
        return 0;
    }

    if (config->ship_count < 0) return 0;

    for (int i = 0; i < config->ship_count; i++) {
        const ship_spec_t* ship = &config->ships[i];

        if (!ship_spec_validate(ship)) {
            return 0;
        }

        if (config->scheduler.type == SCHEDULER_EDF) {
            /*
             * EDF necesita periodo para la prueba:
             *   sum(C_i / T_i) <= 1
             */
            if (ship->period_ticks <= 0) {
                return 0;
            }

            /*
             * deadline_ticks ya debe venir calculado como:
             *   ceil(canal.position_count / ship->speed)
             */
            if (ship->deadline_ticks <= 0) {
                return 0;
            }

            /*
             * RT del canal:
             * El tiempo estimado de cruce del barco no puede superar
             * el máximo permitido por el canal.
             */
            if (
                ship->deadline_ticks >
                config->canal.max_crossing_time_ticks
            ) {
                return 0;
            }

            /*
             * Evita que una nueva instancia periódica llegue antes
             * del deadline de la instancia anterior.
             */
            if (ship->period_ticks < ship->deadline_ticks) {
                return 0;
            }
        }
    }

    return 1;
}