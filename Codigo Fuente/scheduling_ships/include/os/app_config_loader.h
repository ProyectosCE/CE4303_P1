/**
 * @file app_config_loader.h
 * @brief Declaraciones para la carga de configuraciones de la aplicación desde un archivo.
 */

#ifndef OS_APP_CONFIG_LOADER_H
#define OS_APP_CONFIG_LOADER_H

#include "os/app_config.h"

/**
 * @brief Carga la configuración de la aplicación desde un archivo.
 *
 * @param path Ruta al archivo de configuración.
 * @param config Puntero a la estructura de configuración donde se almacenarán los datos cargados.
 * @return int 0 si la carga fue exitosa, un valor negativo en caso de error.
 */
int app_config_loader_load_from_file(
    const char* path,
    app_config_t* config
);

#endif