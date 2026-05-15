/**
 * @file flow_control.c
 * @brief Control de flujo/dirección de admisión al canal.
 *
 * @details
 * El canal solo puede admitir barcos en una dirección a la vez mientras haya
 * barcos dentro (no se mezcla tráfico en sentidos opuestos). Este módulo
 * decide cuál dirección puede “abrirse” para admisión cuando el canal está
 * vacío o cuando el modo permite continuar admitiendo.
 *
 * Modos soportados (ver `flow_policy_t`):
 * - `modo_equidad`: alterna por bloques de tamaño $w$ si hay espera en ambos lados.
 * - `modo_letrero`: cambia el “letrero” cada cierto intervalo de ticks.
 * - `modo_tico`: el primer lado que llegue cuando el canal está vacío gana.
 *
 * Separación de responsabilidades:
 * - `flow_control_select_direction()` solo sugiere dirección de admisión.
 * - `flow_control_on_enter()/on_exit()` mantienen contabilidad (barcos dentro,
 *   contadores por bloque, etc.).
 */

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

static void reset_block_counters(
    flow_control_t* fc
) {
    if (fc == 0) return;

    fc->passed_left = 0;
    fc->passed_right = 0;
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

/**
 * @brief Configura el parámetro $w$ del modo equidad.
 *
 * @param fc Estado de control de flujo.
 * @param max_consecutive_same_dir Máximo de barcos admitidos consecutivamente
 *                                 desde la misma dirección antes de “cerrar”
 *                                 y permitir alternar si el otro lado espera.
 */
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

/**
 * @brief Configura el modo letrero.
 *
 * @details
 * El “letrero” define cuál lado puede entrar cuando el canal está vacío.
 * La dirección se alterna cada `sign_interval_ticks`.
 *
 * @param fc Estado de control de flujo.
 * @param sign_interval_ticks Periodo de alternancia (ticks).
 * @param now_ticks Tick actual para inicializar el contador.
 */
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

/**
 * @brief Indica si una dirección puede entrar dado el estado actual.
 *
 * @details
 * Regla base: si hay dirección activa (canal no vacío), solo esa dirección.
 */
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

/**
 * @brief Notifica al control de flujo que un barco entró al canal.
 *
 * @details
 * Actualiza:
 * - dirección activa si el canal estaba vacío
 * - contadores por bloque (equidad)
 * - `ships_inside`
 */
void flow_control_on_enter(
    flow_control_t* fc,
    ship_direction_t dir
) {
    if (fc == 0) return;

    if (fc->active_direction == FLOW_DIR_NONE) {
        fc->active_direction = dir;
    }

    /*
     * Si cambia el sentido del bloque, se reinicia el conteo.
     */
    if (fc->last_direction != dir) {
        fc->last_direction = dir;
        reset_block_counters(fc);
    }

    /*
     * Se cuenta cuando el barco ENTRA, no cuando sale.
     * Esto es necesario para respetar w en modo equidad.
     */
    if (dir == DIR_LEFT_TO_RIGHT) {
        fc->passed_left++;
    } else if (dir == DIR_RIGHT_TO_LEFT) {
        fc->passed_right++;
    }

    fc->ships_inside++;
}

/**
 * @brief Notifica que un barco salió del canal.
 *
 * @details
 * Cuando `ships_inside` llega a 0, se libera la dirección activa.
 */
void flow_control_on_exit(
    flow_control_t* fc,
    ship_direction_t dir
) {
    (void)dir;

    if (fc == 0) return;

    if (fc->ships_inside > 0) {
        fc->ships_inside--;
    }

    /*
     * Cuando el canal queda vacío, se libera la dirección.
     */
    if (fc->ships_inside == 0) {
        fc->active_direction = FLOW_DIR_NONE;
    }
}

/**
 * @brief **[FLUJO — EQUIDAD]** Alterna direcciones en bloques de tamaño `max_consecutive_same_dir`.
 */
static int seleccionar_modo_equidad(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting
) {
    if (fc == 0) return FLOW_DIR_NONE;

    if (!left_waiting && !right_waiting) {
        return FLOW_DIR_NONE;
    }

    /*
     * Si hay barcos dentro, se mantiene la dirección activa.
     */
    if (fc->ships_inside > 0 &&
        fc->active_direction != FLOW_DIR_NONE) {

        int dir = fc->active_direction;
        int other = opposite_direction(dir);

        int same_waiting = waiting_for_direction(
            dir,
            left_waiting,
            right_waiting
        );

        int other_waiting = waiting_for_direction(
            other,
            left_waiting,
            right_waiting
        );

        /*
         * Si no hay más barcos del mismo lado, no se admite nadie más.
         * Se espera a que el canal se vacíe.
         */
        if (!same_waiting) {
            return FLOW_DIR_NONE;
        }

        /*
         * Si ya se admitieron w barcos y hay barcos del otro lado,
         * se cierra la admisión de este lado.
         */
        if (current_block_count(fc, dir) >= fc->max_consecutive_same_dir) {
            if (other_waiting) {
                return FLOW_DIR_NONE;
            }

            /*
             * Si no hay barcos al otro lado, se repite el mismo lado
             * con un nuevo bloque de w barcos.
             */
            reset_block_counters(fc);
        }

        return dir;
    }

    /*
     * Canal vacío.
     * Si solo hay barcos en un lado, pasa ese lado.
     */
    if (left_waiting && !right_waiting) {
        if (fc->last_direction == DIR_LEFT_TO_RIGHT &&
            fc->passed_left >= fc->max_consecutive_same_dir) {
            reset_block_counters(fc);
        }

        return DIR_LEFT_TO_RIGHT;
    }

    if (!left_waiting && right_waiting) {
        if (fc->last_direction == DIR_RIGHT_TO_LEFT &&
            fc->passed_right >= fc->max_consecutive_same_dir) {
            reset_block_counters(fc);
        }

        return DIR_RIGHT_TO_LEFT;
    }

    /*
     * Hay barcos en ambos lados.
     */
    if (fc->last_direction == FLOW_DIR_NONE) {
        return DIR_LEFT_TO_RIGHT;
    }

    if (fc->last_direction == DIR_LEFT_TO_RIGHT) {
        if (fc->passed_left < fc->max_consecutive_same_dir) {
            return DIR_LEFT_TO_RIGHT;
        }

        return DIR_RIGHT_TO_LEFT;
    }

    if (fc->last_direction == DIR_RIGHT_TO_LEFT) {
        if (fc->passed_right < fc->max_consecutive_same_dir) {
            return DIR_RIGHT_TO_LEFT;
        }

        return DIR_LEFT_TO_RIGHT;
    }

    return DIR_LEFT_TO_RIGHT;
}

static void actualizar_modo_letrero(
    flow_control_t* fc,
    int now_ticks
) {
    if (fc == 0) return;

    if (fc->last_direction == FLOW_DIR_NONE) {
        fc->last_direction = DIR_LEFT_TO_RIGHT;
        fc->last_sign_switch_tick = now_ticks;
        return;
    }

    if (fc->sign_interval_ticks <= 0) {
        fc->sign_interval_ticks = 1;
    }

    int elapsed = now_ticks - fc->last_sign_switch_tick;

    if (elapsed >= fc->sign_interval_ticks) {
        fc->last_direction = opposite_direction(fc->last_direction);
        fc->last_sign_switch_tick = now_ticks;
    }
}

/**
 * @brief **[FLUJO — LETRERO]** Solo admite el lado indicado por `last_direction` (alterna cada intervalo).
 */
static int seleccionar_modo_letrero(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting,
    int now_ticks
) {
    if (fc == 0) return FLOW_DIR_NONE;

    actualizar_modo_letrero(fc, now_ticks);

    if (!left_waiting && !right_waiting) {
        return FLOW_DIR_NONE;
    }

    /*
     * Si hay barcos dentro, no se mete dirección contraria.
     */
    if (fc->ships_inside > 0 &&
        fc->active_direction != FLOW_DIR_NONE) {

        if (fc->active_direction == fc->last_direction) {
            return fc->active_direction;
        }

        return FLOW_DIR_NONE;
    }

    if (fc->last_direction == DIR_LEFT_TO_RIGHT && left_waiting) {
        return DIR_LEFT_TO_RIGHT;
    }

    if (fc->last_direction == DIR_RIGHT_TO_LEFT && right_waiting) {
        return DIR_RIGHT_TO_LEFT;
    }

    return FLOW_DIR_NONE;
}

/**
 * @brief **[FLUJO — TICO]** Con canal vacío, gana el primer lado con barcos esperando.
 */
static int seleccionar_modo_tico(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting
) {
    if (fc == 0) return FLOW_DIR_NONE;

    /*
     * Si hay barcos dentro, se mantiene la dirección activa.
     */
    if (fc->ships_inside > 0 &&
        fc->active_direction != FLOW_DIR_NONE) {

        return fc->active_direction;
    }

    /*
     * Si el canal está vacío, el primer lado disponible define dirección.
     */
    if (left_waiting) {
        return DIR_LEFT_TO_RIGHT;
    }

    if (right_waiting) {
        return DIR_RIGHT_TO_LEFT;
    }

    return FLOW_DIR_NONE;
}

/**
 * @brief Elige dirección de admisión según política de flujo del canal.
 *
 * @param left_waiting Barcos esperando sentido IZQ→DER.
 * @param right_waiting Barcos esperando sentido DER→IZQ.
 * @param now_ticks Tick actual (modo letrero).
 * @return Dirección seleccionada o `FLOW_DIR_NONE` si no hay admisión.
 */
int flow_control_select_direction(
    flow_control_t* fc,
    int left_waiting,
    int right_waiting,
    int now_ticks
) {
    if (fc == 0) return FLOW_DIR_NONE;

    int selected = FLOW_DIR_NONE;

    switch (fc->policy) {
        case modo_equidad:
            selected = seleccionar_modo_equidad(
                fc,
                left_waiting,
                right_waiting
            );
            break;

        case modo_letrero:
            selected = seleccionar_modo_letrero(
                fc,
                left_waiting,
                right_waiting,
                now_ticks
            );
            break;

        case modo_tico:
            selected = seleccionar_modo_tico(
                fc,
                left_waiting,
                right_waiting
            );
            break;

        default:
            selected = FLOW_DIR_NONE;
            break;
    }

    /*
     * Si el canal está vacío, la selección define la dirección.
     * Si el canal tiene barcos y selected es NONE, se cierra admisión
     * sin borrar la dirección activa.
     */
    if (fc->ships_inside == 0) {
        fc->active_direction = selected;
    } else if (selected != FLOW_DIR_NONE) {
        fc->active_direction = selected;
    }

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
    if (fc == 0) {
        return 0;
    }

    return fc->ships_inside;
}

/**
 * @brief Ajusta contabilidad cuando un barco se suspende/preempta.
 *
 * @details
 * En este modelo la suspensión saca un barco del canal “físico”, por lo que
 * `ships_inside` debe decrementar. Si llega a 0 se libera la dirección.
 */
void flow_control_on_suspend(
    flow_control_t* fc,
    ship_direction_t dir
) {
    (void)dir;

    if (fc == 0) return;

    if (fc->ships_inside > 0) {
        fc->ships_inside--;
    }

    if (fc->ships_inside == 0) {
        fc->active_direction = FLOW_DIR_NONE;
    }
}

/**
 * @brief Ajusta contabilidad cuando un barco es restaurado dentro del canal.
 */
void flow_control_on_restore(
    flow_control_t* fc,
    ship_direction_t dir
) {
    if (fc == 0) return;

    if (fc->active_direction == FLOW_DIR_NONE) {
        fc->active_direction = (int)dir;
    }

    fc->ships_inside++;
}