/**
 * @file ship_scheduler_factory.h
 * @brief Declaraciones para la inicialización de planificadores de barcos desde configuraciones.
 */

#ifndef OS_SHIP_SCHEDULER_FACTORY_H
#define OS_SHIP_SCHEDULER_FACTORY_H

#include "os/app_config.h"
#include "os/scheduler/ship_scheduler.h"

/**
 * @brief Inicializa un planificador de barcos a partir de una configuración de aplicación.
 *
 * @param scheduler Puntero al planificador a inicializar.
 * @param config Puntero a la configuración de la aplicación.
 * @return int 0 si la inicialización fue exitosa, un valor negativo en caso de error.
 */
int ship_scheduler_factory_init_from_config(
    ship_scheduler_t* scheduler,
    const app_config_t* config
);

#endif