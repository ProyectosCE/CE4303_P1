#include "app_config.h"

/**
 * @file app_config.c
 * @brief Configuración editable por el usuario (archivo init).
 *
 * @details
 * - `k_app_config` es la configuración "cruda" editable.
 * - `app_config_get_effective()` construye una configuración efectiva con
 *   valores por defecto cuando el usuario ingresa datos inválidos.
 */

#define APP_DEFAULT_CANAL_LENGTH 100
#define APP_DEFAULT_TICK_DELAY_MS 1000

#define APP_DEFAULT_PRIORITY 1
#define APP_DEFAULT_SPEED 1
#define APP_DEFAULT_ARRIVAL_TICKS 0
#define APP_DEFAULT_DEADLINE_TICKS 50

static int is_valid_policy(sched_policy_t policy) {
    switch (policy) {
        case SHIP_SCHED_FIFO:
        case SHIP_SCHED_PRIORITY:
        case SHIP_SCHED_SJF:
        case SHIP_SCHED_SRTN:
        case SHIP_SCHED_EDF:
        case SHIP_SCHED_RR:
            return 1;
        default:
            return 0;
    }
}

static ship_direction_t sanitize_direction(ship_direction_t dir) {
    if (dir == DIR_LEFT || dir == DIR_RIGHT) return dir;
    return DIR_LEFT;
}

static const app_config_t k_app_config = {
    .canal_length = 100,
    .tick_delay_ms = 1000,

    .policy = SHIP_SCHED_RR,

    .scheduler = {
        .rr_quantum_ticks = SCHEDULER_DEFAULT_RR_QUANTUM_TICKS,
    },

    .ship_count = 4,
    .ships = {
        // id, dir,        prio, speed, arrival, deadline, wcet, period
        { 1,  DIR_LEFT,     2,    10,      0,       50,      0,    0 },
        { 2,  DIR_RIGHT,    1,     5,      0,       40,      0,    0 },
        { 3,  DIR_LEFT,     3,    20,      3,       30,      0,    0 },
        { 4,  DIR_RIGHT,    2,     8,      5,       60,      0,    0 },
    },
};

const app_config_t* app_config_get(void) {
    return &k_app_config;
}

void app_config_get_effective(app_config_t* out) {
    if (out == 0) return;

    const app_config_t* in = app_config_get();

    // Defaults globales (si el usuario se equivoca, se aplica esto).
    out->canal_length = APP_DEFAULT_CANAL_LENGTH;
    out->tick_delay_ms = APP_DEFAULT_TICK_DELAY_MS;
    out->policy = SHIP_SCHED_FIFO;
    out->scheduler.rr_quantum_ticks = SCHEDULER_DEFAULT_RR_QUANTUM_TICKS;
    out->ship_count = 0;

    if (in == 0) return;

    // Globales: solo se aplican si son válidos.
    if (in->canal_length > 0) out->canal_length = in->canal_length;
    if (in->tick_delay_ms > 0) out->tick_delay_ms = in->tick_delay_ms;
    if (is_valid_policy(in->policy)) out->policy = in->policy;

    if (in->scheduler.rr_quantum_ticks > 0) {
        out->scheduler.rr_quantum_ticks = in->scheduler.rr_quantum_ticks;
    }

    // Ships: se sanitizan campo por campo.
    int count = in->ship_count;
    if (count < 0) count = 0;
    if (count > APP_MAX_TOTAL_SHIPS) count = APP_MAX_TOTAL_SHIPS;
    out->ship_count = count;

    for (int i = 0; i < count; i++) {
        app_ship_config_t sc = in->ships[i];

        if (sc.id <= 0) sc.id = i + 1;
        sc.direction = sanitize_direction(sc.direction);

        if (sc.priority <= 0) sc.priority = APP_DEFAULT_PRIORITY;
        if (sc.speed <= 0) sc.speed = APP_DEFAULT_SPEED;

        if (sc.arrival_time_ticks < 0) sc.arrival_time_ticks = APP_DEFAULT_ARRIVAL_TICKS;
        if (sc.deadline_ticks <= 0) sc.deadline_ticks = APP_DEFAULT_DEADLINE_TICKS;

        if (sc.wcet_ticks < 0) sc.wcet_ticks = 0;
        if (sc.period_ticks < 0) sc.period_ticks = 0;

        out->ships[i] = sc;
    }
}
