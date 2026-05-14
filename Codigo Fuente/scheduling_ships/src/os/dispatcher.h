#ifndef DISPATCHER_H
#define DISPATCHER_H

#include "canal.h"
#include "scheduler.h"

/**
 * @file dispatcher.h
 * @brief Dispatcher: puente entre scheduler y canal (cambio de contexto).
 *
 * @details
 * El dispatcher encapsula operaciones de "despacho" y "cambio de contexto":
 *
 * - Dispatch: seleccionar un PCB y hacerlo entrar al canal.
 * - Context switch: retirar el PCB actual (preemptado), re-encolarlo, y
 *   despachar el siguiente.
 *
 * Este módulo no decide políticas: delega decisiones al scheduler.
 */

void dispatcher_dispatch_to_canal(canal_t* canal, pcb_t* pcb);
void dispatcher_context_switch(canal_t* canal);

#endif
