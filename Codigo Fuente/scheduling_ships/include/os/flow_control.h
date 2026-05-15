#ifndef OS_FLOW_CONTROL_H
#define OS_FLOW_CONTROL_H

#include "os/ship.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FLOW_DIR_NONE (-1)

typedef enum {
    modo_equidad = 0,
    modo_letrero,
    modo_tico
} flow_policy_t;

typedef struct {
    flow_policy_t policy;

    int active_direction;
    int last_direction;

    int ships_inside;

    /*
     * passed_left:
     * cantidad de barcos aceptados desde la cola izquierda
     * en el bloque actual.
     *
     * passed_right:
     * cantidad de barcos aceptados desde la cola derecha
     * en el bloque actual.
     */
    int passed_left;
    int passed_right;

    int max_consecutive_same_dir;

    int sign_interval_ticks;
    int last_sign_switch_tick;
} flow_control_t;

void flow_control_init(
    flow_control_t* fc,
    flow_policy_t policy
);

void flow_control_configurar_modo_equidad(
    flow_control_t* fc,
    int max_consecutive_same_dir
);

void flow_control_configurar_modo_letrero(
    flow_control_t* fc,
    int sign_interval_ticks,
    int now_ticks
);

int flow_control_puede_entrar(
    const flow_control_t* fc,
    ship_direction_t dir
);

void flow_control_on_enter(
    flow_control_t* fc,
    ship_direction_t dir
);

void flow_control_on_exit(
    flow_control_t* fc,
    ship_direction_t dir
);

int flow_control_select_direction(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting,
    int now_ticks
);

void flow_control_on_suspend(
    flow_control_t* fc,
    ship_direction_t dir
);

void flow_control_on_restore(
    flow_control_t* fc,
    ship_direction_t dir
);

int flow_control_get_active_direction(
    const flow_control_t* fc
);

int flow_control_get_ships_inside(
    const flow_control_t* fc
);

#ifdef __cplusplus
}
#endif

#endif