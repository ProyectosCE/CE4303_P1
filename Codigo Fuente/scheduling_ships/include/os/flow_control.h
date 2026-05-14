#ifndef OS_FLOW_CONTROL_H
#define OS_FLOW_CONTROL_H

#include "os/ship.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FLOW_POLICY_FAIRNESS = 0,
    FLOW_POLICY_SIGN,
    FLOW_POLICY_TICO
} flow_policy_t;

typedef struct {
    flow_policy_t policy;

    int active_direction;
    int last_direction;

    int ships_inside;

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

void flow_control_configure_fairness(
    flow_control_t* fc,
    int max_consecutive_same_dir
);

void flow_control_configure_sign(
    flow_control_t* fc,
    int sign_interval_ticks,
    int now_ticks
);

int flow_control_can_enter(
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