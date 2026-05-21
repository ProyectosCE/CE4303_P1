/**
 * @file app.h
 * @brief Declaraciones de las funciones principales de la aplicación.
 */

#ifndef OS_APP_H
#define OS_APP_H

#include "io/io_snapshot.h"
#include "os/ship.h"

/**
 * @brief Inicializa la aplicación.
 *
 * @return int 0 si la inicialización fue exitosa, un valor negativo en caso de error.
 */
int app_init(void);

/**
 * @brief Inicializa la aplicación desde un archivo de configuración.
 *
 * @param config_path Ruta al archivo de configuración.
 * @return int 0 si la inicialización fue exitosa, un valor negativo en caso de error.
 */
int app_init_from_config_file(
    const char* config_path
);

/**
 * @brief Bucle principal de la aplicación.
 */
void app_loop(void);

/**
 * @brief Verifica si la aplicación ha terminado su ejecución.
 *
 * @return int 1 si la aplicación ha terminado, 0 en caso contrario.
 */
int app_is_done(void);

/**
 * @brief Libera los recursos asociados a la aplicación.
 */
void app_destroy(void);

/**
 * @brief Ejecuta la aplicación desde un archivo de configuración.
 *
 * @param config_path Ruta al archivo de configuración.
 * @param max_ticks Número máximo de ticks a ejecutar.
 * @return int 0 si la ejecución fue exitosa, un valor negativo en caso de error.
 */
int app_run_from_config_file(
    const char* config_path,
    int max_ticks
);

/**
 * @brief Copia una instantánea de entrada/salida.
 *
 * @param out_snapshot Puntero a la estructura donde se almacenará la instantánea.
 * @return int 0 si la copia fue exitosa, un valor negativo en caso de error.
 */
int app_copy_io_snapshot(
    io_snapshot_t* out_snapshot
);

/**
 * @brief Maneja cambios en la intrusión ultrasónica.
 *
 * @param active Indica si la intrusión está activa (1) o inactiva (0).
 */
void app_on_ultrasonic_intrusion_changed(int active);

/**
 * @brief Obtiene el estado de la intrusión ultrasónica.
 *
 * @return int 1 si la intrusión está activa, 0 en caso contrario.
 */
int app_get_intrusion_active(void);

/**
 * @brief Solicita la creación de un nuevo barco.
 *
 * @param direction Dirección del barco.
 * @param priority Prioridad del barco.
 * @param period_ticks Período en ticks.
 * @param new_ship_id_out Puntero donde se almacenará el ID del nuevo barco.
 * @return int 0 si la solicitud fue exitosa, un valor negativo en caso de error.
 */
int app_request_new_ship(
    ship_direction_t direction,
    int priority,
    int period_ticks,
    int* new_ship_id_out
);

/**
 * @brief Solicita el apagado de la aplicación.
 *
 * @return int 0 si la solicitud fue exitosa, un valor negativo en caso de error.
 */
int app_request_shutdown(void);

/**
 * @brief Verifica si se ha solicitado el apagado de la aplicación.
 *
 * @return int 1 si se ha solicitado el apagado, 0 en caso contrario.
 */
int app_shutdown_requested(void);

#endif