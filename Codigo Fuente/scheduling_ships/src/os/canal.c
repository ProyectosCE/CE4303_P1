#include "canal.h"
#include "../platform/interface.h"
#include <stdio.h>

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

    char buffer[128];
    snprintf(buffer, sizeof(buffer),
        "Barco %d ENTRA al canal (prio=%d, speed=%d, time=%d)",
        ship->id,
        ship->priority,
        ship->speed,
        ship->remaining_time
    );

    platform_log(buffer);

    return 1;
}

// Actualizar canal (simular paso del tiempo)
void canal_update(canal_t* canal) {
    if (!canal->occupied || canal->current_ship == 0) {
        return;
    }

    ship_t* s = canal->current_ship;

    char buffer[128];

    // Mostrar estado actual
    snprintf(buffer, sizeof(buffer),
        "Barco %d en canal... tiempo restante: %d",
        s->id,
        s->remaining_time
    );
    platform_log(buffer);

    s->remaining_time--;

    if (s->remaining_time <= 0) {

        snprintf(buffer, sizeof(buffer),
            "Barco %d SALE del canal",
            s->id
        );
        platform_log(buffer);

        s->state = STATE_DONE;

        canal->occupied = 0;
        canal->current_ship = 0;
    }
}

// Ver si está libre
int canal_is_free(canal_t* canal) {
    return canal->occupied == 0;
}