#include "pcb.h"

/**
 * @file pcb.c
 * @brief Implementación de helpers de PCB.
 */

pcb_t pcb_create(const ship_t* ship, int arrival_time, int deadline) {
    pcb_t p;

    // Copia completa del barco para mantener el PCB autocontenido.
    p.ship = *ship;

    p.remaining_time = ship->remaining_time;
    p.state = STATE_WAITING;
    p.ship.state = p.state;

    // Tiempos base; el scheduler puede sobrescribir arrival_time al liberar.
    p.arrival_time = arrival_time;
    p.deadline = deadline;

    // EDF / Tiempo real: defaults conservadores; se ajustan al liberar (submit).
    p.wcet_ticks = ship->remaining_time;
    p.period_ticks = deadline;
    p.abs_deadline = 0;

    // Para RR: quantum se inicializa al despachar.
    p.quantum = 0;

    // Canal: aún no ha entrado.
    p.canal_pos = -1;
    p.canal_ctx = 0;

    // Movimiento: aún no hay intentos.
    p.last_move_result = 0;
    p.blocked_by_id = -1;

#if defined(ARDUINO)
    p.task_handle = 0;
#endif

    return p;
}