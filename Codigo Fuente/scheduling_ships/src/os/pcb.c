#include "pcb.h"

pcb_t pcb_create(const ship_t* ship, int arrival_time, int deadline) {
    pcb_t p;

    p.ship = *ship;  // copia completa

    p.remaining_time = ship->remaining_time;
    p.state = STATE_WAITING;
    p.ship.state = p.state;

    // NUEVO
    p.arrival_time = arrival_time;
    p.deadline = deadline;

    // EDF / Tiempo real (valores por defecto; se ajustan al liberar la tarea)
    p.wcet_ticks = ship->remaining_time;
    p.period_ticks = deadline;
    p.abs_deadline = 0;

    // Para RR 
    p.quantum = 0;

    return p;
}