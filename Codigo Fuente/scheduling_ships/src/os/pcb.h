#ifndef PCB_H
#define PCB_H

#include "ship.h"

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

/**
 * @file pcb.h
 * @brief Definición del PCB (Process Control Block).
 *
 * @details
 * Un PCB representa el "proceso" asociado a un barco dentro del sistema.
 * Contiene:
 * - Parámetros del barco (copiados en `ship`).
 * - Estado/contabilidad de ejecución (remaining_time, quantum, state).
 * - Parámetros de tiempo real (EDF): arrival_time, deadline, abs_deadline,
 *   wcet_ticks (C) y period_ticks (T).
 */

typedef struct {
    /** Datos del barco (copia local usada por el sistema). */
    ship_t ship;

    /** Tiempo restante de ejecución en ticks (se decrementa en `canal_update`). */
    int remaining_time;

    /** Estado del proceso (WAITING/READY/RUNNING/DONE). */
    ship_state_t state;

    /** Tiempo de llegada (release) efectivo al sistema (ticks). */
    int arrival_time;

    /** Deadline relativo (ticks) definido por el usuario/config. */
    int deadline;

    // EDF / Tiempo real
    /** Worst-Case Execution Time (C). Si no se define, se aproxima con el tiempo del barco. */
    int wcet_ticks;

    /** Período (T) para el test U = Σ(C/T). Si no se define, se usa deadline. */
    int period_ticks;

    /** Deadline absoluto: arrival_time + deadline. Se calcula al liberar en EDF. */
    int abs_deadline;

    /** Quantum restante (solo RR). Se inicializa al despachar y se consume en `scheduler_tick`. */
    int quantum;

    /** Posición actual en el canal (0..length-1). -1 si aún no ha entrado. */
    int canal_pos;

    /** Contexto del canal para la vTask (se interpreta como `canal_t*`). */
    void* canal_ctx;

    /** Resultado del último intento de movimiento en el canal: 1 movió, 0 bloqueado, 2 salió. */
    int last_move_result;

    /** Si last_move_result==0, id del barco que bloquea (o -1 si desconocido). */
    int blocked_by_id;

#if defined(ARDUINO)
    /** Handle de la vTask asociada al barco (cuando aplique). */
    TaskHandle_t task_handle;
#endif

} pcb_t;

/**
 * @brief Crea un PCB a partir de un barco.
 *
 * @param ship Barco base.
 * @param arrival_time Tiempo de llegada inicial (puede ser sobrescrito al liberar).
 * @param deadline Deadline relativo (ticks).
 *
 * @return PCB inicializado.
 */
pcb_t pcb_create(const ship_t* ship, int arrival_time, int deadline);

#endif