/**
 * @file leds_cola.h
 * @brief Interfaz de actualización del estado visual de las colas de LEDs.
 */

#ifndef IO_LEDS_COLA_H
#define IO_LEDS_COLA_H

#include "io/io_snapshot.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Instantánea compatible con la plataforma para una cola de LEDs.
 *
 * El arreglo priority define el color/estado de cada posición:
 * 0 = apagado, 1 = verde, 2 = naranja, 3 = morado.
 */
typedef struct {
    int priority[LEDS_COLA_MAX_POS];
} leds_cola_snapshot_t;

/**
 * @brief Inicializa el subsistema de LEDs de cola.
 */
void leds_cola_init(void);

/**
 * @brief Actualiza el estado visual de las colas de LEDs con una instantánea nueva.
 *
 * @param snapshot Puntero a la instantánea de LEDs a aplicar.
 */
void leds_cola_update(
    const cola_leds_snapshot_t* snapshot
);

/**
 * @brief Obtiene las instantáneas almacenadas para ambas colas de LEDs.
 *
 * @param left_out Puntero donde se copiará la instantánea de la cola izquierda.
 * @param right_out Puntero donde se copiará la instantánea de la cola derecha.
 * @return int 0 si la operación fue exitosa, un valor negativo en caso de error.
 */
int leds_cola_get_snapshots(
    leds_cola_snapshot_t* left_out,
    leds_cola_snapshot_t* right_out
);

#ifdef __cplusplus
}
#endif

#endif