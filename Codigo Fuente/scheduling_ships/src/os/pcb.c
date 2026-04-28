#include "pcb.h"

pcb_t pcb_create(const ship_t* ship) {
    pcb_t p;

    p.ship = *ship;  // copia completa
    p.remaining_time = ship->remaining_time;
    p.state = STATE_WAITING;

    return p;
}