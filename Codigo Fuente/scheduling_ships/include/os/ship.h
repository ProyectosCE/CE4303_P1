typedef enum {
typedef enum {
typedef struct {

/**
 * @file ship.h
 * @brief Estructuras básicas para modelar un barco.
 *
 * Un barco representa la entidad "externa" al sistema (lo que el usuario define).
 * Dentro del OS, su ejecución se representa con un PCB extendido.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef SHIP_H
#define SHIP_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @def DIR_LEFT
 * @brief Alias para dirección izquierda (deprecado, usar DIR_LEFT_TO_RIGHT).
 */
#define DIR_LEFT  DIR_LEFT_TO_RIGHT

/**
 * @def DIR_RIGHT
 * @brief Alias para dirección derecha (deprecado, usar DIR_RIGHT_TO_LEFT).
 */
#define DIR_RIGHT DIR_RIGHT_TO_LEFT

/**
 * @def SHIP_PATROL_PRIORITY
 * @brief Prioridad por defecto para barcos patrulla.
 */
#define SHIP_PATROL_PRIORITY 3

/**
 * @def SHIP_PATROL_DEFAULT_SPEED
 * @brief Velocidad por defecto para barcos patrulla.
 */
#define SHIP_PATROL_DEFAULT_SPEED 20

/**
 * @def SHIP_PESCA_PRIORITY
 * @brief Prioridad por defecto para barcos de pesca.
 */
#define SHIP_PESCA_PRIORITY 2

/**
 * @def SHIP_PESCA_DEFAULT_SPEED
 * @brief Velocidad por defecto para barcos de pesca.
 */
#define SHIP_PESCA_DEFAULT_SPEED 14

/**
 * @def SHIP_NORMAL_PRIORITY
 * @brief Prioridad por defecto para barcos normales.
 */
#define SHIP_NORMAL_PRIORITY 1

/**
 * @def SHIP_NORMAL_DEFAULT_SPEED
 * @brief Velocidad por defecto para barcos normales.
 */
#define SHIP_NORMAL_DEFAULT_SPEED 8

/**
 * @enum ship_direction_t
 * @brief Direcciones posibles de navegación de un barco.
 */
typedef enum {
    DIR_LEFT_TO_RIGHT = 0, /**< De izquierda a derecha. */
    DIR_RIGHT_TO_LEFT = 1  /**< De derecha a izquierda. */
} ship_direction_t;

/**
 * @enum ship_state_t
 * @brief Estados posibles de un barco.
 */
typedef enum {
    STATE_WAITING, /**< Esperando para entrar al canal. */
    STATE_READY,   /**< Listo para ejecutar. */
    STATE_RUNNING, /**< En ejecución. */
    STATE_DONE     /**< Finalizado. */
} ship_state_t;

/**
 * @struct ship_t
 * @brief Estructura base para modelar un barco.
 *
 * Incluye identificador, dirección, prioridad, velocidad, tiempo restante y estado.
 */
typedef struct {
    int id;                    /**< Identificador único del barco. */
    ship_direction_t direction;/**< Dirección de navegación. */
    int priority;              /**< Prioridad del barco. */
    int speed;                 /**< Velocidad del barco. */
    int remaining_time;        /**< Tiempo restante estimado. */
    ship_state_t state;        /**< Estado actual del barco. */
} ship_t;

/**
 * @brief Crea un barco con parámetros de configuración.
 *
 * Calcula un tiempo estimado `thread.remaining_time` basado en largo del canal / velocidad.
 *
 * @param id Identificador del barco.
 * @param dir Dirección de navegación.
 * @param priority Prioridad asignada.
 * @param speed Velocidad asignada.
 * @param canal_length Largo del canal para estimar tiempo.
 * @return Barco inicializado.
 */
ship_t ship_create(int id, ship_direction_t dir, int priority, int speed, int canal_length);

/**
 * @brief Imprime (log) información del barco.
 * @param ship Puntero al barco a imprimir.
 */
void ship_print(const ship_t* ship);

/**
 * @brief Función principal de la tarea de barco (para RTOS).
 * @param arg Argumento de la tarea (PCB o barco).
 */
void ship_task(void* arg);

#ifdef __cplusplus
}
#endif

#endif