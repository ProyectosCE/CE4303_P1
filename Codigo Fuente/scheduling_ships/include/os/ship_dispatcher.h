
/**
 * @file ship_dispatcher.h
 * @brief Despacho y control de barcos en el canal.
 *
 * Define funciones para inicializar el despachador, controlar patrullas y despachar barcos al canal.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef OS_SHIP_DISPATCHER_H
#define OS_SHIP_DISPATCHER_H

#include "os/canal.h"
#include "os/ship_thread.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Inicializa el despachador de barcos.
 */
void ship_dispatcher_init(void);

/**
 * @name Control de patrullas
 * Funciones para gestionar barcos patrulla en espera y su dirección.
 * @{
 */

/**
 * @brief Indica si hay patrullas esperando en cualquier dirección.
 * @return 1 si hay patrullas esperando, 0 si no.
 */
int ship_scheduler_has_patrol_waiting(void);

/**
 * @brief Indica si hay patrullas esperando en la dirección dada.
 * @param dir Dirección a consultar.
 * @return 1 si hay patrullas esperando, 0 si no.
 */
int ship_scheduler_has_patrol_waiting_in_direction(
    int dir
);

/**
 * @brief Selecciona la dirección para despachar patrullas.
 * @return Dirección seleccionada.
 */
int ship_scheduler_select_patrol_direction(void);

/** @} */

/**
 * @brief Despacha un barco al canal.
 * @param canal Puntero al canal.
 * @param pcb Puntero al PCB del barco.
 * @param now_ticks Tick actual.
 */
void ship_dispatcher_dispatch_to_canal(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks
);

/**
 * @brief Notifica que un barco ha finalizado su recorrido.
 * @param pcb Puntero al PCB del barco finalizado.
 */
void ship_dispatcher_on_finished(
    ship_thread_t* pcb
);

#ifdef __cplusplus
}
#endif

#endif