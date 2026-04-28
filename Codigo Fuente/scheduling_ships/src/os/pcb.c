#include "pcb.h"

pcb_t pcb_create(const ship_t* ship, int arrival_time, int deadline) {
    pcb_t p;

    p.ship = *ship;  // copia completa

    p.remaining_time = ship->remaining_time;
    p.state = STATE_WAITING;

    // NUEVO
    p.arrival_time = arrival_time;
    p.deadline = deadline;

    // Para RR (valor inicial grande por ahora)
    p.quantum = 9999;

    return p;
}