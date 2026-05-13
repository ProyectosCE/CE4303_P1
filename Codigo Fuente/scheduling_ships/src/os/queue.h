#ifndef OS_QUEUE_H
#define OS_QUEUE_H

#include "pcb.h"

#define MAX_SHIPS 4

/**
 * @file queue.h
 * @brief Cola circular de PCBs.
 *
 * @details
 * Implementación simple de cola circular para almacenar punteros a `pcb_t`.
 * Se usa como estructura base del scheduler.
 *
 * Capacidad:
 * - MAX_SHIPS es la capacidad POR COLA.
 * - En este proyecto hay dos colas (izquierda y derecha), por lo que el máximo
 *   total en espera puede llegar a 2*MAX_SHIPS.
 */

typedef struct {
    pcb_t* data[MAX_SHIPS];
    int front;
    int rear;
    int size;
} queue_t;

/** @brief Inicializa la cola (vacía). */
void queue_init(queue_t* q);
/** @brief Indica si la cola está vacía. */
int queue_is_empty(queue_t* q);
/** @brief Indica si la cola está llena. */
int queue_is_full(queue_t* q);

/**
 * @brief Encola un PCB.
 * @return 1 si se encoló, 0 si la cola estaba llena.
 */
int queue_enqueue(queue_t* q, pcb_t* pcb);

/**
 * @brief Desencola el PCB del frente.
 * @return PCB o NULL si está vacía.
 */
pcb_t* queue_dequeue(queue_t* q);

/**
 * @brief Observa (peek) el PCB del frente sin removerlo.
 * @return PCB o NULL si está vacía.
 */
pcb_t* queue_peek(queue_t* q);

#endif