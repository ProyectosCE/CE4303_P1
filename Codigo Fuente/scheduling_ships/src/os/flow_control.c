#include "os/flow_control.h"

static int opposite_direction(int dir) {
    if (dir == DIR_LEFT_TO_RIGHT) return DIR_RIGHT_TO_LEFT;
    if (dir == DIR_RIGHT_TO_LEFT) return DIR_LEFT_TO_RIGHT;
    return FLOW_DIR_NONE;
}

static int waiting_for_direction(
    int dir,
    int left_waiting,
    int right_waiting
) {
    if (dir == DIR_LEFT_TO_RIGHT) {
        return left_waiting;
    }

    if (dir == DIR_RIGHT_TO_LEFT) {
        return right_waiting;
    }

    return 0;
}

static int current_block_count(
    const flow_control_t* fc,
    int dir
) {
    if (fc == 0) return 0;

    if (dir == DIR_LEFT_TO_RIGHT) {
        return fc->passed_left;
    }

    if (dir == DIR_RIGHT_TO_LEFT) {
        return fc->passed_right;
    }

    return 0;
}

static void reset_block_counter(
    flow_control_t* fc,
    int dir
) {
    if (fc == 0) return;

    if (dir == DIR_LEFT_TO_RIGHT) {
        fc->passed_left = 0;
        fc->passed_right = 0;
    } else if (dir == DIR_RIGHT_TO_LEFT) {
        fc->passed_left = 0;
        fc->passed_right = 0;
    }
}

void flow_control_init(
    flow_control_t* fc,
    flow_policy_t policy
) {
    if (fc == 0) return;

    fc->policy = policy;

    fc->active_direction = FLOW_DIR_NONE;
    fc->last_direction = FLOW_DIR_NONE;

    fc->ships_inside = 0;

    fc->passed_left = 0;
    fc->passed_right = 0;

    fc->max_consecutive_same_dir = 2;

    fc->sign_interval_ticks = 5;
    fc->last_sign_switch_tick = 0;
}

void flow_control_configurar_modo_equidad(
    flow_control_t* fc,
    int max_consecutive_same_dir
) {
    if (fc == 0) return;

    if (max_consecutive_same_dir <= 0) {
        max_consecutive_same_dir = 1;
    }

    fc->max_consecutive_same_dir = max_consecutive_same_dir;
}

void flow_control_configurar_modo_letrero(
    flow_control_t* fc,
    int sign_interval_ticks,
    int now_ticks
) {
    if (fc == 0) return;

    if (sign_interval_ticks <= 0) {
        sign_interval_ticks = 1;
    }

    fc->sign_interval_ticks = sign_interval_ticks;
    fc->last_sign_switch_tick = now_ticks;

    if (fc->last_direction == FLOW_DIR_NONE) {
        fc->last_direction = DIR_LEFT_TO_RIGHT;
    }
}

int flow_control_puede_entrar(
    const flow_control_t* fc,
    ship_direction_t dir
) {
    if (fc == 0) return 0;

    if (fc->active_direction == FLOW_DIR_NONE) {
        return 1;
    }

    return fc->active_direction == dir;
}