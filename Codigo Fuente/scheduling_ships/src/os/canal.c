#include "canal.h"
#include "../platform/interface.h"

// Inicializar canal
void canal_init(canal_t* canal, int length) {
    canal->length = length;
    canal->occupied = 0;
    canal->current_ship = 0;
}

// Intentar entrar
int canal_try_enter(canal_t* canal, ship_t* ship) {
    if (canal->occupied) {
        return 0; // ocupado
    }

    canal->occupied = 1;
    canal->current_ship = ship;

    ship->state = STATE_RUNNING;

    platform_log("Barco entra al canal");

    return 1;
}

// Actualizar canal (simular paso del tiempo)
void canal_update(canal_t* canal) {
    if (!canal->occupied || canal->current_ship == 0) {
        return;
    }

    ship_t* s = canal->current_ship;

    s->remaining_time--;

    if (s->remaining_time <= 0) {
        s->state = STATE_DONE;

        platform_log("Barco sale del canal");

        canal->occupied = 0;
        canal->current_ship = 0;
    }
}

// Ver si está libre
int canal_is_free(canal_t* canal) {
    return canal->occupied == 0;
}