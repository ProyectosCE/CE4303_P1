#ifndef SHIP_H
#define SHIP_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file ship.h
 * @brief Estructuras básicas para modelar un barco.
 *
 * @details
 * Un barco representa la entidad "externa" al sistema (lo que el usuario define).
 * Dentro del OS, su ejecución se representa con un PCB.
 */

// Alias temporales mientras hacemos el cambio
#define DIR_LEFT  DIR_LEFT_TO_RIGHT
#define DIR_RIGHT DIR_RIGHT_TO_LEFT

#define SHIP_PATROL_PRIORITY 3
#define SHIP_PATROL_DEFAULT_SPEED 20

#define SHIP_PESCA_PRIORITY 2
#define SHIP_PESCA_DEFAULT_SPEED 14

#define SHIP_NORMAL_PRIORITY 1
#define SHIP_NORMAL_DEFAULT_SPEED 8


typedef enum {
    DIR_LEFT_TO_RIGHT = 0,
    DIR_RIGHT_TO_LEFT = 1
} ship_direction_t;

typedef enum {
    STATE_WAITING,
    STATE_READY,
    STATE_RUNNING,
    STATE_DONE
} ship_state_t;

typedef struct {
    int id;
    ship_direction_t direction;
    int priority;
    int speed;
    int remaining_time;
    ship_state_t state;
} ship_t;

/**
 * @brief Crea un barco con parámetros de configuración.
 *
 * @details
 * Calcula un tiempo estimado `thread.remaining_time` basado en largo del canal / velocidad.
 */
ship_t ship_create(int id, ship_direction_t dir, int priority, int speed, int canal_length);

/** @brief Imprime (log) información del barco. */
void ship_print(const ship_t* ship);

void ship_task(void* arg);

#ifdef __cplusplus
}
#endif

#endif