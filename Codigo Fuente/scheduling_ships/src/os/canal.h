#ifndef CANAL_H
#define CANAL_H

#include "ship.h"

typedef struct {
    int length;
    int occupied;          // 0 = libre, 1 = ocupado
    ship_t* current_ship;  // barco actual en el canal
} canal_t;

// Inicializar canal
void canal_init(canal_t* canal, int length);

// Intentar entrar al canal
int canal_try_enter(canal_t* canal, ship_t* ship);

// Avanzar tiempo dentro del canal
void canal_update(canal_t* canal);

// Ver si está libre
int canal_is_free(canal_t* canal);

#endif