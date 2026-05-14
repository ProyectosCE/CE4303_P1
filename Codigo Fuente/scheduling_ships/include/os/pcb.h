#ifndef OS_PCB_H
#define OS_PCB_H

#include "os/ship_thread.h"

/*
 * Puente temporal.
 * El código viejo todavía usa ship_thread_t y pcb_create().
 * Más adelante reemplazamos todo por ship_thread_t y ship_thread_create().
 */

typedef ship_thread_t ship_thread_t;

#define pcb_create ship_thread_create

#endif