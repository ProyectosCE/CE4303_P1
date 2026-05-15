typedef struct {
typedef struct {
typedef struct {

/**
 * @file oled_canal.h
 * @brief Visualización del canal en pantalla OLED.
 *
 * Proporciona las definiciones, estructuras y funciones para mostrar el estado del canal y los barcos
 * en una pantalla OLED, útil para monitoreo visual en sistemas embebidos.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef IO_OLED_CANAL_H
#define IO_OLED_CANAL_H

#include "os/canal.h"
#include "os/ship.h"
#include <ul_thread.h>

/**
 * @def OLED_CANAL_WIDTH
 * @brief Ancho de la pantalla OLED en píxeles.
 */
#ifndef OLED_CANAL_WIDTH
#define OLED_CANAL_WIDTH 128
#endif

/**
 * @def OLED_CANAL_HEIGHT
 * @brief Alto de la pantalla OLED en píxeles.
 */
#ifndef OLED_CANAL_HEIGHT
#define OLED_CANAL_HEIGHT 64
#endif

/**
 * @def OLED_PRIO_LOW_MAX
 * @brief Prioridad máxima considerada baja para visualización.
 */
#ifndef OLED_PRIO_LOW_MAX
#define OLED_PRIO_LOW_MAX 1
#endif

/**
 * @def OLED_PRIO_MED_MAX
 * @brief Prioridad máxima considerada media para visualización.
 */
#ifndef OLED_PRIO_MED_MAX
#define OLED_PRIO_MED_MAX 2
#endif

/**
 * @def OLED_CANAL_TASK_STACK_BYTES
 * @brief Tamaño de stack para la tarea OLED (en bytes).
 */
#ifndef OLED_CANAL_TASK_STACK_BYTES
#define OLED_CANAL_TASK_STACK_BYTES 8192
#endif

/**
 * @def OLED_CANAL_MAX_SHIPS
 * @brief Máximo número de barcos visualizables simultáneamente.
 */
#ifndef OLED_CANAL_MAX_SHIPS
#define OLED_CANAL_MAX_SHIPS CANAL_MAX_ACTIVE
#endif

/**
 * @struct oled_canal_task_config_t
 * @brief Configuración para la tarea de visualización OLED.
 */
typedef struct {
    int core_id;   /**< Núcleo donde se ejecutará la tarea. */
    int priority;  /**< Prioridad de la tarea. */
} oled_canal_task_config_t;

/**
 * @struct oled_ship_snapshot_t
 * @brief Estado instantáneo de un barco para visualización.
 *
 * Incluye parámetros de identificación, posición, tiempos y estados.
 */
typedef struct {
    int id;                    /**< Identificador del barco. */
    int direction;             /**< Dirección del barco. */
    int priority;              /**< Prioridad del barco. */
    int speed;                 /**< Velocidad del barco. */
    int canal_pos;             /**< Posición en el canal. */
    int total_time;            /**< Tiempo total estimado. */
    int remaining_time;        /**< Tiempo restante. */
    int quantum;               /**< Quantum restante (si aplica). */
    ship_state_t ship_state;   /**< Estado lógico del barco. */
    ul_thread_state_t thread_state; /**< Estado del hilo asociado. */
} oled_ship_snapshot_t;

/**
 * @struct oled_canal_snapshot_list_t
 * @brief Lista de snapshots de barcos para visualización.
 */
typedef struct {
    int count; /**< Cantidad de barcos en la lista. */
    oled_ship_snapshot_t ships[OLED_CANAL_MAX_SHIPS]; /**< Arreglo de snapshots. */
} oled_canal_snapshot_list_t;

/**
 * @brief Inicializa la visualización OLED del canal.
 * @param canal_length Largo del canal a mostrar.
 */
void oled_canal_init(int canal_length);

/**
 * @brief Actualiza la visualización OLED con el estado actual del canal.
 * @param canal Puntero al canal.
 */
void oled_canal_update(const canal_t* canal);

/**
 * @brief Actualiza la visualización OLED con el snapshot de un barco.
 * @param canal_len Largo del canal.
 * @param ship Puntero al snapshot del barco.
 */
void oled_canal_update_snapshot(
    int canal_len,
    const oled_ship_snapshot_t* ship
);

/**
 * @brief Actualiza la visualización OLED con una lista de snapshots de barcos.
 * @param canal_len Largo del canal.
 * @param list Puntero a la lista de snapshots.
 */
void oled_canal_update_snapshot_list(
    int canal_len,
    const oled_canal_snapshot_list_t* list
);

/**
 * @brief Limpia la pantalla OLED.
 */
void oled_canal_clear(void);

/**
 * @brief Inicia la tarea de visualización OLED con la configuración dada.
 * @param config Puntero a la configuración de la tarea.
 */
void oled_canal_start_task(
    const oled_canal_task_config_t* config
);

/**
 * @brief Publica un snapshot de barco en la visualización OLED.
 * @param canal_len Largo del canal.
 * @param ship Puntero al snapshot del barco.
 */
void oled_canal_publish_snapshot(
    int canal_len,
    const oled_ship_snapshot_t* ship
);

/**
 * @brief Publica una lista de snapshots de barcos en la visualización OLED.
 * @param canal_len Largo del canal.
 * @param list Puntero a la lista de snapshots.
 */
void oled_canal_publish_snapshot_list(
    int canal_len,
    const oled_canal_snapshot_list_t* list
);

#endif