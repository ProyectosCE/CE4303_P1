/**
 * @file main_sim.h
 * @brief Interfaz pública para ejecutar la simulación en entorno PC.
 */

#ifndef SIM_MAIN_SIM_H
#define SIM_MAIN_SIM_H

/**
 * @brief Ruta por defecto al archivo de configuración de la simulación.
 */
#ifndef PC_SIM_DEFAULT_CONFIG_PATH
#define PC_SIM_DEFAULT_CONFIG_PATH "data/app_config.json"
#endif

/**
 * @brief Límite máximo de ticks para la ejecución por defecto en PC.
 */
#ifndef PC_SIM_MAX_TICKS
#define PC_SIM_MAX_TICKS 100000
#endif

/**
 * @brief Ejecuta la simulación usando los parámetros proporcionados.
 *
 * @param config_path Ruta al archivo de configuración a utilizar.
 * @param max_ticks Número máximo de ticks que la simulación puede ejecutar.
 * @return int 0 si la ejecución fue exitosa, un valor negativo en caso de error.
 */
int pc_sim_run(
    const char* config_path,
    int max_ticks
);

#endif