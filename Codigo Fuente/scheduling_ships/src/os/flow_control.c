#include "os/flow_control.h"

#define FLOW_DIR_NONE (-1)

static int opposite_direction(int dir) {
    if (dir == DIR_LEFT) return DIR_RIGHT;
    if (dir == DIR_RIGHT) return DIR_LEFT;
    return FLOW_DIR_NONE;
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

void flow_control_configure_fairness(
    flow_control_t* fc,
    int max_consecutive_same_dir
) {
    if (fc == 0) return;

    if (max_consecutive_same_dir <= 0) {
        max_consecutive_same_dir = 1;
    }

    fc->max_consecutive_same_dir = max_consecutive_same_dir;
}

void flow_control_configure_sign(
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
}

int flow_control_can_enter(
    const flow_control_t* fc,
    ship_direction_t dir
) {
    if (fc == 0) return 0;

    if (fc->active_direction == FLOW_DIR_NONE) {
        return 1;
    }

    return fc->active_direction == dir;
}

void flow_control_on_enter(
    flow_control_t* fc,
    ship_direction_t dir
) {
    if (fc == 0) return;

    if (fc->active_direction == FLOW_DIR_NONE) {
        fc->active_direction = dir;
    }

    fc->ships_inside++;
}

void flow_control_on_exit(
    flow_control_t* fc,
    ship_direction_t dir
) {
    if (fc == 0) return;

    if (fc->ships_inside > 0) {
        fc->ships_inside--;
    }

    if (dir == DIR_LEFT) {
        fc->passed_left++;
        fc->passed_right = 0;
        fc->last_direction = DIR_LEFT;
    } else if (dir == DIR_RIGHT) {
        fc->passed_right++;
        fc->passed_left = 0;
        fc->last_direction = DIR_RIGHT;
    }

    if (fc->ships_inside == 0) {
        fc->active_direction = FLOW_DIR_NONE;
    }
}

static int select_fairness_direction(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting
) {
    if (fc == 0) return FLOW_DIR_NONE;

    if (!left_waiting && !right_waiting) {
        return FLOW_DIR_NONE;
    }

    if (left_waiting && !right_waiting) {
        return DIR_LEFT;
    }

    if (!left_waiting && right_waiting) {
        return DIR_RIGHT;
    }

    if (fc->last_direction == DIR_LEFT &&
        fc->passed_left >= fc->max_consecutive_same_dir) {
        return DIR_RIGHT;
    }

    if (fc->last_direction == DIR_RIGHT &&
        fc->passed_right >= fc->max_consecutive_same_dir) {
        return DIR_LEFT;
    }

    if (fc->last_direction == DIR_LEFT) {
        return DIR_RIGHT;
    }

    return DIR_LEFT;
}

static int select_sign_direction(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting,
    int now_ticks
) {
    if (fc == 0) return FLOW_DIR_NONE;

    if (!left_waiting && !right_waiting) {
        return FLOW_DIR_NONE;
    }

    if (fc->last_direction == FLOW_DIR_NONE) {
        return left_waiting ? DIR_LEFT : DIR_RIGHT;
    }

    int elapsed = now_ticks - fc->last_sign_switch_tick;

    if (elapsed >= fc->sign_interval_ticks) {
        int opposite = opposite_direction(fc->last_direction);

        if (opposite == DIR_LEFT && left_waiting) {
            fc->last_sign_switch_tick = now_ticks;
            return DIR_LEFT;
        }

        if (opposite == DIR_RIGHT && right_waiting) {
            fc->last_sign_switch_tick = now_ticks;
            return DIR_RIGHT;
        }
    }

    if (fc->last_direction == DIR_LEFT && left_waiting) {
        return DIR_LEFT;
    }

    if (fc->last_direction == DIR_RIGHT && right_waiting) {
        return DIR_RIGHT;
    }

    return left_waiting ? DIR_LEFT : DIR_RIGHT;
}

static int select_tico_direction(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting
) {
    if (fc == 0) return FLOW_DIR_NONE;

    /*
     * Política Tico inicial:
     * - Si solo hay barcos de un lado, pasa ese lado.
     * - Si hay barcos en ambos lados, alterna.
     *
     * Si el enunciado del proyecto define otra regla específica para Tico,
     * este es el único lugar que se cambia.
     */

    if (!left_waiting && !right_waiting) {
        return FLOW_DIR_NONE;
    }

    if (left_waiting && !right_waiting) {
        return DIR_LEFT;
    }

    if (!left_waiting && right_waiting) {
        return DIR_RIGHT;
    }

    if (fc->last_direction == DIR_LEFT) {
        return DIR_RIGHT;
    }

    return DIR_LEFT;
}

int flow_control_select_direction(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting,
    int now_ticks
) {
    if (fc == 0) return FLOW_DIR_NONE;

    if (fc->ships_inside > 0 && fc->active_direction != FLOW_DIR_NONE) {
        return fc->active_direction;
    }

    int selected = FLOW_DIR_NONE;

    switch (fc->policy) {
        case FLOW_POLICY_FAIRNESS:
            selected = select_fairness_direction(
                fc,
                left_waiting,
                right_waiting
            );
            break;

        case FLOW_POLICY_SIGN:
            selected = select_sign_direction(
                fc,
                left_waiting,
                right_waiting,
                now_ticks
            );
            break;

        case FLOW_POLICY_TICO:
            selected = select_tico_direction(
                fc,
                left_waiting,
                right_waiting
            );
            break;

        default:
            selected = FLOW_DIR_NONE;
            break;
    }

    fc->active_direction = selected;

    return selected;
}

int flow_control_get_active_direction(
    const flow_control_t* fc
) {
    if (fc == 0) return FLOW_DIR_NONE;
    return fc->active_direction;
}

int flow_control_get_ships_inside(
    const flow_control_t* fc
) {
    if (fc == 0) return 0;
    return fc->ships_inside;
}