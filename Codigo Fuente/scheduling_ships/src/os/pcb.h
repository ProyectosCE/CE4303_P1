#ifndef PCB_H
#define PCB_H

#include "ship.h"

typedef struct {
    ship_t ship;          // Datos del barco
    int remaining_time;   // Tiempo restante de ejecución
    ship_state_t state;   // Estado del proceso

    int arrival_time;     // Tiempo de llegada
    int deadline;         // Deadline (EDF)
    int quantum;          // Quantum restante (RR)

} pcb_t;

// Crear PCB a partir de ship
pcb_t pcb_create(const ship_t* ship, int arrival_time, int deadline);

#endif