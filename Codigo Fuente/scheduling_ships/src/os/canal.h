#ifndef CANAL_H
#define CANAL_H

#include "pcb.h"

/**
 * @file canal.h
 * @brief Modelo del recurso compartido "canal" y su ejecución simulada.
 *
 * @details
 * El canal representa el recurso donde un barco se ejecuta.
 * - Si está ocupado, hay un PCB en ejecución (`current`).
 * - Si está libre, `current` es NULL.
 *
 * Este módulo es deliberadamente simple:
 * - No decide a quién ejecutar (eso es del scheduler).
 * - Solo modela entrada/salida, preempción (remover actual) y avance del tiempo.
 */

typedef struct {
    int length;
    int occupied;
    pcb_t* current;

    /**
     * Estado del recurso compartido (posiciones del canal).
     * Cada celda contiene el id del barco, o -1 si está libre.
     */
    int cells[128];
} canal_t;

/**
 * @brief Inicializa el canal con un largo fijo.
 * @param canal Canal a inicializar.
 * @param length Longitud del canal (influye en tiempo de barco al crearlo).
 */
void canal_init(canal_t* canal, int length);

/**
 * @brief Intenta hacer entrar un PCB al canal.
 * @return 1 si entró, 0 si el canal estaba ocupado.
 */
int canal_try_enter(canal_t* canal, pcb_t* pcb);

/**
 * @brief Avanza 1 paso (una posición) a un barco dentro del canal.
 *
 * @return 1 si se movió, 0 si está bloqueado (celda siguiente ocupada),
 *         2 si salió del canal (terminó).
 */
int canal_step_ship(canal_t* canal, pcb_t* pcb);

/**
 * @brief Avanza 1 tick de ejecución del PCB actual.
 *
 * @details
 * Decrementa `remaining_time`. Si llega a 0, marca DONE y libera el canal.
 */
pcb_t* canal_update(canal_t* canal);

/** @brief Indica si el canal está libre. */
int canal_is_free(canal_t* canal);

/**
 * @brief Remueve el PCB actual del canal (preempción).
 * @return El PCB removido (o NULL si no había).
 */
pcb_t* canal_remove_current(canal_t* canal);

#endif