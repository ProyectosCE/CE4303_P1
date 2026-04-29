#include "app_config.h"

#include "os_log.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#if !defined(ARDUINO)
    #include <stdio.h>
#endif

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

#define APP_CONFIG_INI_PATH "app_config.ini"

static int is_valid_policy(sched_policy_t policy);

static char* trim_in_place(char* s) {
    if (s == 0) return 0;

    while (*s != '\0' && isspace((unsigned char)*s)) {
        s++;
    }

    char* end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) {
        end[-1] = '\0';
        end--;
    }

    return s;
}

static int str_ieq(const char* a, const char* b) {
    if (a == 0 || b == 0) return 0;
    while (*a != '\0' && *b != '\0') {
        unsigned char ca = (unsigned char)*a;
        unsigned char cb = (unsigned char)*b;
        if (tolower(ca) != tolower(cb)) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int parse_int(const char* s, int* out) {
    if (s == 0 || out == 0) return 0;

    char* end = 0;
    long v = strtol(s, &end, 10);
    if (end == s) return 0;
    while (*end != '\0' && isspace((unsigned char)*end)) end++;
    if (*end != '\0') return 0;
    *out = (int)v;
    return 1;
}

static int parse_policy_value(const char* value, sched_policy_t* out_policy) {
    if (value == 0 || out_policy == 0) return 0;

    // Primero: aceptar nombres (case-insensitive)
    if (str_ieq(value, "FIFO")) { *out_policy = SHIP_SCHED_FIFO; return 1; }
    if (str_ieq(value, "PRIORITY") || str_ieq(value, "PRIO")) { *out_policy = SHIP_SCHED_PRIORITY; return 1; }
    if (str_ieq(value, "SJF")) { *out_policy = SHIP_SCHED_SJF; return 1; }
    if (str_ieq(value, "SRTN")) { *out_policy = SHIP_SCHED_SRTN; return 1; }
    if (str_ieq(value, "EDF")) { *out_policy = SHIP_SCHED_EDF; return 1; }
    if (str_ieq(value, "RR") || str_ieq(value, "ROUNDROBIN") || str_ieq(value, "ROUND_ROBIN")) {
        *out_policy = SHIP_SCHED_RR;
        return 1;
    }

    // Alternativa: aceptar valor numérico del enum
    int as_int = 0;
    if (parse_int(value, &as_int)) {
        sched_policy_t p = (sched_policy_t)as_int;
        if (is_valid_policy(p)) {
            *out_policy = p;
            return 1;
        }
    }

    return 0;
}

static int parse_direction_value(const char* value, ship_direction_t* out_dir) {
    if (value == 0 || out_dir == 0) return 0;

    if (str_ieq(value, "LEFT") || str_ieq(value, "L") || str_ieq(value, "IZQUIERDA")) {
        *out_dir = DIR_LEFT;
        return 1;
    }
    if (str_ieq(value, "RIGHT") || str_ieq(value, "R") || str_ieq(value, "DERECHA")) {
        *out_dir = DIR_RIGHT;
        return 1;
    }

    int as_int = 0;
    if (parse_int(value, &as_int)) {
        ship_direction_t d = (ship_direction_t)as_int;
        if (d == DIR_LEFT || d == DIR_RIGHT) {
            *out_dir = d;
            return 1;
        }
    }

    return 0;
}

static int parse_ship_section_index(const char* section_name, int* out_index_0_based) {
    if (section_name == 0 || out_index_0_based == 0) return 0;

    // Acepta: ship1, ship_1, ship-1
    const char* p = section_name;
    if (!(tolower((unsigned char)p[0]) == 's' && tolower((unsigned char)p[1]) == 'h' &&
          tolower((unsigned char)p[2]) == 'i' && tolower((unsigned char)p[3]) == 'p')) {
        return 0;
    }
    p += 4;
    if (*p == '_' || *p == '-') p++;
    if (!isdigit((unsigned char)*p)) return 0;

    int idx1 = 0;
    if (!parse_int(p, &idx1)) return 0;
    if (idx1 <= 0) return 0;
    if (idx1 > APP_MAX_TOTAL_SHIPS) return 0;
    *out_index_0_based = idx1 - 1;
    return 1;
}

static void strip_inline_comment(char* line) {
    if (line == 0) return;

    for (char* p = line; *p != '\0'; p++) {
        if (*p == ';' || *p == '#') {
            *p = '\0';
            return;
        }
    }
}

static int app_config_try_load_ini(app_config_t* raw_in_out) {
    if (raw_in_out == 0) return 0;

#if defined(ARDUINO)
    // En ESP32/Arduino no se asume un filesystem POSIX disponible.
    // Se mantiene el flujo actual usando defaults compilados.
    return 0;
#else
    FILE* f = fopen(APP_CONFIG_INI_PATH, "r");
    if (f == 0) {
        return 0;
    }

    os_logf("CFG: cargando %s", APP_CONFIG_INI_PATH);

    enum {
        SEC_NONE = 0,
        SEC_GLOBAL,
        SEC_SCHEDULER,
        SEC_SHIP
    } section = SEC_NONE;

    int current_ship_index = -1;
    int ship_count_explicit = 0;

    char line_buf[256];
    while (fgets(line_buf, sizeof(line_buf), f) != 0) {
        strip_inline_comment(line_buf);
        char* line = trim_in_place(line_buf);
        if (line == 0 || *line == '\0') continue;

        // Section header: [name]
        if (*line == '[') {
            char* close = strchr(line, ']');
            if (close == 0) continue;
            *close = '\0';
            char* name = trim_in_place(line + 1);

            current_ship_index = -1;
            if (name != 0 && str_ieq(name, "global")) {
                section = SEC_GLOBAL;
                continue;
            }
            if (name != 0 && str_ieq(name, "scheduler")) {
                section = SEC_SCHEDULER;
                continue;
            }
            int ship_idx0 = -1;
            if (name != 0 && parse_ship_section_index(name, &ship_idx0)) {
                section = SEC_SHIP;
                current_ship_index = ship_idx0;
                // Si el usuario no define ship_count explícito, inferimos del máximo shipN.
                if (!ship_count_explicit && raw_in_out->ship_count < (ship_idx0 + 1)) {
                    raw_in_out->ship_count = ship_idx0 + 1;
                }
                continue;
            }

            section = SEC_NONE;
            continue;
        }

        // key=value
        char* eq = strchr(line, '=');
        if (eq == 0) continue;
        *eq = '\0';
        char* key = trim_in_place(line);
        char* value = trim_in_place(eq + 1);
        if (key == 0 || value == 0 || *key == '\0') continue;

        if (section == SEC_GLOBAL) {
            int v = 0;
            if (str_ieq(key, "canal_length") && parse_int(value, &v)) {
                raw_in_out->canal_length = v;
            } else if (str_ieq(key, "tick_delay_ms") && parse_int(value, &v)) {
                raw_in_out->tick_delay_ms = v;
            } else if (str_ieq(key, "policy")) {
                sched_policy_t p;
                if (parse_policy_value(value, &p)) {
                    raw_in_out->policy = p;
                }
            } else if (str_ieq(key, "ship_count") && parse_int(value, &v)) {
                ship_count_explicit = 1;
                raw_in_out->ship_count = v;
            }
        } else if (section == SEC_SCHEDULER) {
            int v = 0;
            if (str_ieq(key, "rr_quantum_ticks") && parse_int(value, &v)) {
                raw_in_out->scheduler.rr_quantum_ticks = v;
            }
        } else if (section == SEC_SHIP && current_ship_index >= 0 && current_ship_index < APP_MAX_TOTAL_SHIPS) {
            if (ship_count_explicit && raw_in_out->ship_count <= current_ship_index) {
                continue;
            }

            app_ship_config_t* sc = &raw_in_out->ships[current_ship_index];
            int v = 0;
            if (str_ieq(key, "id") && parse_int(value, &v)) {
                sc->id = v;
            } else if (str_ieq(key, "direction")) {
                ship_direction_t d;
                if (parse_direction_value(value, &d)) {
                    sc->direction = d;
                }
            } else if (str_ieq(key, "priority") && parse_int(value, &v)) {
                sc->priority = v;
            } else if (str_ieq(key, "speed") && parse_int(value, &v)) {
                sc->speed = v;
            } else if (str_ieq(key, "arrival_time_ticks") && parse_int(value, &v)) {
                sc->arrival_time_ticks = v;
            } else if (str_ieq(key, "deadline_ticks") && parse_int(value, &v)) {
                sc->deadline_ticks = v;
            } else if (str_ieq(key, "wcet_ticks") && parse_int(value, &v)) {
                sc->wcet_ticks = v;
            } else if (str_ieq(key, "period_ticks") && parse_int(value, &v)) {
                sc->period_ticks = v;
            }
        }
    }

    fclose(f);
    return 1;
#endif
}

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

    // Partimos de defaults compilados y luego aplicamos overrides desde INI (si existe).
    app_config_t raw = *app_config_get();
    (void)app_config_try_load_ini(&raw);
    const app_config_t* in = &raw;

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
