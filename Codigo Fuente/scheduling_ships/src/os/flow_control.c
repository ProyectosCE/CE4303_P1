#include "os/flow_control.h"

static int flow_direction_is_valid(ship_direction_t direction) {
    return (
        direction == SHIP_DIRECTION_LTR ||
        direction == SHIP_DIRECTION_RTL
    );
}

static ship_direction_t flow_default_direction(
    ship_direction_t direction
) {
    if (flow_direction_is_valid(direction)) {
        return direction;
    }

    return SHIP_DIRECTION_LTR;
}

static int flow_has_ready_for_direction(
    const flow_control_context_t* ctx,
    ship_direction_t direction
) {
    if (ctx == 0) return 0;

    if (direction == SHIP_DIRECTION_LTR) {
        return ctx->ready_ltr_count > 0;
    }

    if (direction == SHIP_DIRECTION_RTL) {
        return ctx->ready_rtl_count > 0;
    }

    return 0;
}

static int flow_has_ready_opposite(
    const flow_control_context_t* ctx,
    ship_direction_t direction
) {
    if (ctx == 0) return 0;

    if (direction == SHIP_DIRECTION_LTR) {
        return ctx->ready_rtl_count > 0;
    }

    if (direction == SHIP_DIRECTION_RTL) {
        return ctx->ready_ltr_count > 0;
    }

    return 0;
}

static ship_direction_t flow_opposite_direction(
    ship_direction_t direction
) {
    if (direction == SHIP_DIRECTION_LTR) {
        return SHIP_DIRECTION_RTL;
    }

    if (direction == SHIP_DIRECTION_RTL) {
        return SHIP_DIRECTION_LTR;
    }

    return SHIP_DIRECTION_NONE;
}

static ship_direction_t flow_choose_tico_direction(
    flow_control_t* flow,
    const flow_control_context_t* ctx
) {
    if (flow == 0 || ctx == 0) {
        return SHIP_DIRECTION_NONE;
    }

    if (ctx->canal_active_direction != SHIP_DIRECTION_NONE) {
        return ctx->canal_active_direction;
    }

    int has_ltr = ctx->ready_ltr_count > 0;
    int has_rtl = ctx->ready_rtl_count > 0;

    if (has_ltr && !has_rtl) {
        return SHIP_DIRECTION_LTR;
    }

    if (!has_ltr && has_rtl) {
        return SHIP_DIRECTION_RTL;
    }

    if (!has_ltr && !has_rtl) {
        return SHIP_DIRECTION_NONE;
    }

    const ship_t* ltr = ctx->ready_ltr_front;
    const ship_t* rtl = ctx->ready_rtl_front;

    if (ltr != 0 && rtl != 0) {
        if (ltr->thread.arrival_time < rtl->thread.arrival_time) {
            return SHIP_DIRECTION_LTR;
        }

        if (rtl->thread.arrival_time < ltr->thread.arrival_time) {
            return SHIP_DIRECTION_RTL;
        }
    }

    if (flow->last_direction == SHIP_DIRECTION_LTR) {
        return SHIP_DIRECTION_RTL;
    }

    if (flow->last_direction == SHIP_DIRECTION_RTL) {
        return SHIP_DIRECTION_LTR;
    }

    return SHIP_DIRECTION_LTR;
}

static void flow_update_tico(
    flow_control_t* flow,
    const flow_control_context_t* ctx
) {
    if (flow == 0 || ctx == 0) return;

    flow->gate_state = FLOW_GATE_OPEN;
    flow->allowed_direction = flow_choose_tico_direction(flow, ctx);

    if (flow->allowed_direction != SHIP_DIRECTION_NONE) {
        flow->flow_direction = flow->allowed_direction;
    }
}

static void flow_update_equidad(
    flow_control_t* flow,
    const flow_control_context_t* ctx
) {
    if (flow == 0 || ctx == 0) return;

    if (flow->equidad_w <= 0) {
        flow->allowed_direction = SHIP_DIRECTION_NONE;
        return;
    }

    int has_current =
        flow_has_ready_for_direction(ctx, flow->flow_direction);

    int has_opposite =
        flow_has_ready_opposite(ctx, flow->flow_direction);

    /*
     * DRAINING:
     * Ya dejamos entrar W barcos del lado actual
     * y hay barcos esperando del lado opuesto.
     * Ahora no entra nadie más hasta que el canal quede vacío.
     */
    if (flow->gate_state == FLOW_GATE_DRAINING) {
        flow->allowed_direction = SHIP_DIRECTION_NONE;

        if (ctx->canal_active_count == 0) {
            flow_control_switch_direction(flow);
            flow->equidad_admitted_count = 0;
            flow->gate_state = FLOW_GATE_OPEN;
        }

        return;
    }

    /*
     * No mezclar direcciones.
     */
    if (
        ctx->canal_active_direction != SHIP_DIRECTION_NONE &&
        ctx->canal_active_direction != flow->flow_direction
    ) {
        flow->allowed_direction = SHIP_DIRECTION_NONE;
        return;
    }

    /*
     * Si el canal está vacío, no hay barcos del lado actual
     * y sí hay del lado opuesto, cedemos el turno.
     */
    if (
        ctx->canal_active_count == 0 &&
        !has_current &&
        has_opposite
    ) {
        flow_control_switch_direction(flow);
        flow->equidad_admitted_count = 0;

        has_current =
            flow_has_ready_for_direction(ctx, flow->flow_direction);

        has_opposite =
            flow_has_ready_opposite(ctx, flow->flow_direction);
    }

    /*
     * Regla correcta:
     * W = cantidad de barcos admitidos por ventana.
     *
     * Si ya entraron W y hay barcos opuestos esperando,
     * cerramos entrada y drenamos.
     *
     * Si ya entraron W pero NO hay opuestos, seguimos permitiendo
     * el mismo lado para no dejar el canal ocioso.
     */
    if (
        flow->equidad_admitted_count >= flow->equidad_w &&
        has_opposite
    ) {
        flow->gate_state = FLOW_GATE_DRAINING;
        flow->allowed_direction = SHIP_DIRECTION_NONE;
        return;
    }

    if (!has_current) {
        flow->allowed_direction = SHIP_DIRECTION_NONE;
        return;
    }

    flow->allowed_direction = flow->flow_direction;
}

static void flow_update_letrero_tiempo(
    flow_control_t* flow,
    const flow_control_context_t* ctx
) {
    if (flow == 0 || ctx == 0) return;

    if (flow->letrero_window_ticks <= 0) {
        flow->allowed_direction = SHIP_DIRECTION_NONE;
        return;
    }

    /*
     * Si estamos drenando, no entra nadie.
     * Cuando el canal queda vacío, se cambia de lado.
     */
    if (flow->gate_state == FLOW_GATE_DRAINING) {
        flow->allowed_direction = SHIP_DIRECTION_NONE;

        if (ctx->canal_active_count == 0) {
            flow_control_switch_direction(flow);

            flow->letrero_remaining_ticks =
                flow->letrero_window_ticks;

            flow->gate_state = FLOW_GATE_OPEN;
        }

        return;
    }

    /*
     * Gate abierto:
     * El tiempo del letrero SIEMPRE corre por tick lógico.
     * No depende de si entraron barcos o no.
     */
    if (flow->letrero_remaining_ticks <= 0) {
        flow->letrero_remaining_ticks =
            flow->letrero_window_ticks;
    }

    flow->letrero_remaining_ticks--;

    /*
     * Si se acabó la ventana:
     * - si hay barcos activos, drenar.
     * - si no hay barcos activos, cambiar inmediatamente.
     *
     * Durante intrusión normalmente active_count será 0,
     * entonces cambia de lado aunque no pueda admitir todavía.
     */
    if (flow->letrero_remaining_ticks <= 0) {
        if (ctx->canal_active_count > 0) {
            flow->gate_state = FLOW_GATE_DRAINING;
            flow->allowed_direction = SHIP_DIRECTION_NONE;
            return;
        }

        flow_control_switch_direction(flow);

        flow->letrero_remaining_ticks =
            flow->letrero_window_ticks;

        flow->gate_state = FLOW_GATE_OPEN;
    }

    /*
     * Seguridad:
     * No mezclar direcciones si el canal tiene barcos activos.
     */
    if (
        ctx->canal_active_direction != SHIP_DIRECTION_NONE &&
        ctx->canal_active_direction != flow->flow_direction
    ) {
        flow->allowed_direction = SHIP_DIRECTION_NONE;
        return;
    }

    /*
     * LETRERO habilita el lado actual.
     * Si no hay barcos de ese lado, simplemente no se admitirá nada.
     */
    if (
        flow_has_ready_for_direction(
            ctx,
            flow->flow_direction
        )
    ) {
        flow->allowed_direction = flow->flow_direction;
    } else {
        flow->allowed_direction = SHIP_DIRECTION_NONE;
    }
}

int flow_control_init(
    flow_control_t* flow,
    flow_policy_t policy,
    int equidad_w,
    int letrero_time_ticks,
    ship_direction_t initial_direction
) {
    if (flow == 0) return 0;

    flow->policy = policy;

    flow->flow_direction = flow_default_direction(initial_direction);
    flow->last_direction = SHIP_DIRECTION_NONE;
    flow->allowed_direction = SHIP_DIRECTION_NONE;

    flow->gate_state = FLOW_GATE_OPEN;

    flow->equidad_w = equidad_w;
    flow->equidad_admitted_count = 0;

    flow->letrero_window_ticks = letrero_time_ticks;
    flow->letrero_remaining_ticks = letrero_time_ticks;

    if (flow->policy == FLOW_EQUIDAD && flow->equidad_w <= 0) {
        flow->equidad_w = 1;
    }

    if (
        flow->policy == FLOW_LETRERO_TIEMPO &&
        flow->letrero_window_ticks <= 0
    ) {
        flow->letrero_window_ticks = 1;
        flow->letrero_remaining_ticks = 1;
    }

    return 1;
}

void flow_control_reset(
    flow_control_t* flow
) {
    if (flow == 0) return;

    flow->allowed_direction = SHIP_DIRECTION_NONE;
    flow->gate_state = FLOW_GATE_OPEN;

    flow->equidad_admitted_count = 0;
    flow->letrero_remaining_ticks = flow->letrero_window_ticks;
}

void flow_control_update(
    flow_control_t* flow,
    const flow_control_context_t* ctx
) {
    if (flow == 0 || ctx == 0) return;

    flow->allowed_direction = SHIP_DIRECTION_NONE;

    switch (flow->policy) {
        case FLOW_TICO:
            flow_update_tico(flow, ctx);
            break;

        case FLOW_EQUIDAD:
            flow_update_equidad(flow, ctx);
            break;

        case FLOW_LETRERO_TIEMPO:
            flow_update_letrero_tiempo(flow, ctx);
            break;

        default:
            flow->allowed_direction = SHIP_DIRECTION_NONE;
            break;
    }
}

ship_direction_t flow_control_get_allowed_direction(
    const flow_control_t* flow
) {
    if (flow == 0) {
        return SHIP_DIRECTION_NONE;
    }

    return flow->allowed_direction;
}

void flow_control_on_ship_admitted(
    flow_control_t* flow,
    ship_direction_t direction
) {
    if (flow == 0) return;
    if (!flow_direction_is_valid(direction)) return;

    flow->last_direction = direction;

    /*
     * Para EQUIDAD, este contador puede quedar solo para debug/logs.
     * Ya NO debe decidir cuándo entrar en DRAINING.
     */
    if (flow->policy == FLOW_EQUIDAD) {
        if (direction == flow->flow_direction) {
            flow->equidad_admitted_count++;
        }
    }
}

void flow_control_on_canal_empty(
    flow_control_t* flow
) {
    if (flow == 0) return;

    if (flow->gate_state != FLOW_GATE_DRAINING) {
        return;
    }

    flow_control_switch_direction(flow);
    flow->gate_state = FLOW_GATE_OPEN;

    if (flow->policy == FLOW_EQUIDAD) {
        flow->equidad_admitted_count = 0;
    }

    if (flow->policy == FLOW_LETRERO_TIEMPO) {
        flow_control_reset_window(flow);
    }
}

void flow_control_switch_direction(
    flow_control_t* flow
) {
    if (flow == 0) return;

    ship_direction_t opposite =
        flow_opposite_direction(flow->flow_direction);

    if (opposite != SHIP_DIRECTION_NONE) {
        flow->last_direction = flow->flow_direction;
        flow->flow_direction = opposite;
    }
}

void flow_control_reset_window(
    flow_control_t* flow
) {
    if (flow == 0) return;

    flow->letrero_remaining_ticks = flow->letrero_window_ticks;
}

const char* flow_policy_to_string(flow_policy_t policy) {
    switch (policy) {
        case FLOW_TICO:
            return "TICO";

        case FLOW_EQUIDAD:
            return "EQUIDAD";

        case FLOW_LETRERO_TIEMPO:
            return "LETRERO_TIEMPO";

        default:
            return "UNKNOWN";
    }
}

const char* flow_gate_state_to_string(flow_gate_state_t state) {
    switch (state) {
        case FLOW_GATE_OPEN:
            return "OPEN";

        case FLOW_GATE_DRAINING:
            return "DRAINING";

        default:
            return "UNKNOWN";
    }
}