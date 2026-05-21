/**
 * @file main_sim.c
 * @brief Punto de entrada de la simulación ejecutada en entorno PC.
 */

#include "sim/main_sim.h"

#include "os/app.h"
#include "os/os_log.h"

#include "io/io_task.h"

#include <stdio.h>
#include <stdlib.h>

/**
 * @brief Convierte una cadena a entero positivo con valor de respaldo.
 *
 * Si la cadena es NULL, no representa un entero válido o el valor resultante
 * es menor o igual a cero, se devuelve el valor de respaldo.
 *
 * @param text Cadena de entrada a analizar.
 * @param fallback Valor a devolver cuando la conversión no es válida.
 * @return int Entero positivo convertido o el valor de respaldo.
 */
static int parse_positive_int(
    const char* text,
    int fallback
) {
    if (text == 0) {
        return fallback;
    }

    int value = atoi(text);

    if (value <= 0) {
        return fallback;
    }

    return value;
}

/**
 * @brief Ejecuta la simulación de PC utilizando configuración externa y límite de ticks.
 *
 * Esta función inicializa la aplicación, arranca la tarea de E/S y ejecuta el
 * bucle principal hasta que la aplicación finaliza o se alcanza el número máximo
 * de ticks permitido.
 *
 * @param config_path Ruta al archivo de configuración.
 * @param max_ticks Número máximo de ticks a ejecutar.
 * @return int 0 si la simulación termina correctamente, 1 si se aborta o falla la inicialización.
 */
int pc_sim_run(
    const char* config_path,
    int max_ticks
) {
    if (config_path == 0) {
        config_path = PC_SIM_DEFAULT_CONFIG_PATH;
    }

    if (max_ticks <= 0) {
        max_ticks = PC_SIM_MAX_TICKS;
    }

    os_log_info(
        "PC_SIM: starting simulation config=%s max_ticks=%d",
        config_path,
        max_ticks
    );

    if (!app_init_from_config_file(config_path)) {
        os_log_error("PC_SIM: could not initialize app");
        app_destroy();
        return 1;
    }

    if (!io_task_start(500)) {
    os_log_warn("PC_SIM: IO task could not start");
    }


    int loops = 0;

    while (!app_is_done() && loops < max_ticks) {
        app_loop();
        loops++;
    }

    io_task_stop();

    if (app_is_done()) {
        os_log_info(
            "PC_SIM: simulation finished successfully ticks=%d",
            loops
        );

        app_destroy();
        return 0;
    }

    os_log_warn(
        "PC_SIM: simulation aborted by tick limit ticks=%d max_ticks=%d",
        loops,
        max_ticks
    );

    app_destroy();
    return 1;
}

/**
 * @brief Punto de entrada del ejecutable de simulación en PC.
 *
 * Acepta como argumentos opcionales la ruta de configuración y el número máximo
 * de ticks. Si no se proporcionan, se usan los valores por defecto definidos por
 * la simulación.
 *
 * @param argc Cantidad de argumentos recibidos.
 * @param argv Vector de argumentos de la línea de comandos.
 * @return int Código de salida devuelto por @ref pc_sim_run.
 */
int main(
    int argc,
    char** argv
) {
    const char* config_path = PC_SIM_DEFAULT_CONFIG_PATH;
    int max_ticks = PC_SIM_MAX_TICKS;

    if (argc >= 2) {
        config_path = argv[1];
    }

    if (argc >= 3) {
        max_ticks = parse_positive_int(argv[2], PC_SIM_MAX_TICKS);
    }

    return pc_sim_run(config_path, max_ticks);
}