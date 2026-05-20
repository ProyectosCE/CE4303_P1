#ifndef OS_FLOW_CONTROL_H
#define OS_FLOW_CONTROL_H

#include "os/ship.h"

typedef enum {
    FLOW_TICO = 0,
    FLOW_EQUIDAD,
    FLOW_LETRERO_TIEMPO
} flow_policy_t;

typedef enum {
    FLOW_GATE_OPEN = 0,
    FLOW_GATE_DRAINING
} flow_gate_state_t;

typedef struct {
    int current_tick;

    ship_direction_t canal_active_direction;
    int canal_active_count;

    int ready_ltr_count;
    int ready_rtl_count;

    const ship_t* ready_ltr_front;
    const ship_t* ready_rtl_front;
} flow_control_context_t;

typedef struct {
    flow_policy_t policy;

    ship_direction_t flow_direction;
    ship_direction_t last_direction;
    ship_direction_t allowed_direction;

    flow_gate_state_t gate_state;

    int equidad_w;
    int equidad_admitted_count;

    int letrero_window_ticks;
    int letrero_remaining_ticks;
} flow_control_t;

int flow_control_init(
    flow_control_t* flow,
    flow_policy_t policy,
    int equidad_w,
    int letrero_time_ticks,
    ship_direction_t initial_direction
);

void flow_control_reset(
    flow_control_t* flow
);

void flow_control_update(
    flow_control_t* flow,
    const flow_control_context_t* ctx
);

ship_direction_t flow_control_get_allowed_direction(
    const flow_control_t* flow
);

void flow_control_on_ship_admitted(
    flow_control_t* flow,
    ship_direction_t direction
);

void flow_control_on_canal_empty(
    flow_control_t* flow
);

void flow_control_switch_direction(
    flow_control_t* flow
);

void flow_control_reset_window(
    flow_control_t* flow
);

const char* flow_policy_to_string(flow_policy_t policy);
const char* flow_gate_state_to_string(flow_gate_state_t state);

#endif