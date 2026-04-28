#ifndef CANAL_H
#define CANAL_H

#include "pcb.h"

typedef struct {
    int length;
    int occupied;
    pcb_t* current;
} canal_t;

void canal_init(canal_t* canal, int length);
int canal_try_enter(canal_t* canal, pcb_t* pcb);
void canal_update(canal_t* canal);
int canal_is_free(canal_t* canal);

pcb_t* canal_remove_current(canal_t* canal);

#endif