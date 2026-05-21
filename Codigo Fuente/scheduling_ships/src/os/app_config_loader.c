/**
 * @file app_config_loader.c
 * @brief Cargador de configuracion de la aplicacion desde archivo JSON.
 *
 * Este modulo lee el archivo de configuracion, construye la estructura interna
 * app_config_t y calcula los valores derivados que necesitan los barcos y el
 * scheduler antes de iniciar la simulacion.
 */

#include "os/app_config_loader.h"

#include "os/os_log.h"
#include "platform/interface.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"

#ifndef APP_CONFIG_MAX_BYTES
#define APP_CONFIG_MAX_BYTES 8192
#endif

/**
 * @brief Lee un archivo completo y lo devuelve como una cadena terminada en cero.
 * @param path Ruta del archivo a leer.
 * @return Buffer asignado dinamicamente con el contenido, o NULL si falla.
 */
static char* read_file_to_string(
    const char* path
) {
    if (path == 0) return 0;

#if defined(ARDUINO)

    char* buffer = (char*)malloc(APP_CONFIG_MAX_BYTES);

    if (buffer == 0) {
        return 0;
    }

    int n = platform_read_text_file(
        path,
        buffer,
        APP_CONFIG_MAX_BYTES
    );

    if (n <= 0) {
        free(buffer);
        return 0;
    }

    if (n >= APP_CONFIG_MAX_BYTES) {
        n = APP_CONFIG_MAX_BYTES - 1;
    }

    buffer[n] = '\0';

    return buffer;

#else

    FILE* file = fopen(path, "rb");

    if (file == 0) {
        return 0;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return 0;
    }

    long size = ftell(file);

    if (size < 0) {
        fclose(file);
        return 0;
    }

    rewind(file);

    char* buffer = (char*)malloc((size_t)size + 1u);

    if (buffer == 0) {
        fclose(file);
        return 0;
    }

    size_t read_size = fread(
        buffer,
        1u,
        (size_t)size,
        file
    );

    buffer[read_size] = '\0';

    fclose(file);

    return buffer;

#endif
}

/*
 * Multiplicadores balanceados por prioridad:
 *
 * priority 1 -> 1, 2, 1, 2...
 * priority 2 -> 3, 4, 3, 4...
 * priority 3 -> 5 siempre
 */
/**
 * @brief Estado auxiliar para alternar multiplicadores de velocidad por prioridad.
 */
typedef struct {
    unsigned int rng_state;

    int p1_next_index;
    int p2_next_index;
} speed_multiplier_picker_t;


/**
 * @brief Calcula una division entera con redondeo hacia arriba.
 * @param numerator Numerador de la division.
 * @param denominator Denominador de la division.
 * @return Cociente redondeado hacia arriba, o un valor saturado si el
 * denominador no es valido.
 */
static int app_config_ceil_div(
    int numerator,
    int denominator
) {
    if (denominator <= 0) {
        return 0x7fffffff;
    }

    if (numerator <= 0) {
        return 0;
    }

    return (numerator + denominator - 1) / denominator;
}

/**
 * @brief Avanza el estado del generador lineal congruencial interno.
 * @param state Estado mutable del generador.
 * @return Nuevo valor pseudoaleatorio.
 */
static unsigned int app_config_rng_next(
    unsigned int* state
) {
    if (state == 0) {
        return 1u;
    }

    if (*state == 0u) {
        *state = 1u;
    }

    *state = (*state * 1103515245u) + 12345u;

    return *state;
}

/**
 * @brief Calcula un indice aleatorio dentro del rango solicitado.
 * @param state Estado del generador pseudoaleatorio.
 * @param count Cantidad de opciones disponibles.
 * @return Indice en el rango [0, count).
 */
static int app_config_random_index(
    unsigned int* state,
    int count
) {
    if (count <= 0) {
        return 0;
    }

    return (int)(
        (app_config_rng_next(state) >> 16) %
        (unsigned int)count
    );
}

/**
 * @brief Inicializa el selector de multiplicadores con una semilla concreta.
 * @param picker Estructura de estado del selector.
 * @param seed Semilla inicial para el generador.
 */
static void speed_multiplier_picker_init(
    speed_multiplier_picker_t* picker,
    int seed
) {
    if (picker == 0) {
        return;
    }

    if (seed <= 0) {
        seed = 12345;
    }

    picker->rng_state = (unsigned int)seed;

    picker->p1_next_index = app_config_random_index(
        &picker->rng_state,
        2
    );

    picker->p2_next_index = app_config_random_index(
        &picker->rng_state,
        2
    );
}

/**
 * @brief Selecciona el multiplicador de velocidad segun la prioridad del barco.
 * @param picker Selector con estado interno.
 * @param priority Prioridad del barco.
 * @return Multiplicador efectivo de velocidad.
 */
static int speed_multiplier_picker_pick(
    speed_multiplier_picker_t* picker,
    int priority
) {
    static const int p1_options[] = { 1, 2 };
    static const int p2_options[] = { 3, 4 };

    if (picker == 0) {
        if (priority == 1) return 1;
        if (priority == 2) return 3;
        if (priority == 3) return 5;
        return 1;
    }

    if (priority == 1) {
        int idx = picker->p1_next_index % 2;
        picker->p1_next_index++;

        return p1_options[idx];
    }

    if (priority == 2) {
        int idx = picker->p2_next_index % 2;
        picker->p2_next_index++;

        return p2_options[idx];
    }

    if (priority == 3) {
        return 5;
    }

    return 1;
}

/**
 * @brief Lee un entero de un objeto JSON o devuelve un valor por defecto.
 * @param object Objeto JSON origen.
 * @param name Nombre de la propiedad.
 * @param default_value Valor de respaldo.
 * @return Entero leido o el valor por defecto.
 */
static int json_get_int_or_default(
    const cJSON* object,
    const char* name,
    int default_value
) {
    const cJSON* item =
        cJSON_GetObjectItemCaseSensitive(object, name);

    if (cJSON_IsNumber(item)) {
        return item->valueint;
    }

    return default_value;
}

/**
 * @brief Lee una cadena de un objeto JSON o devuelve NULL.
 * @param object Objeto JSON origen.
 * @param name Nombre de la propiedad.
 * @return Cadena leida o NULL si no existe o no es valida.
 */
static const char* json_get_string_or_null(
    const cJSON* object,
    const char* name
) {
    const cJSON* item =
        cJSON_GetObjectItemCaseSensitive(object, name);

    if (cJSON_IsString(item) && item->valuestring != 0) {
        return item->valuestring;
    }

    return 0;
}

/**
 * @brief Convierte una cadena textual en una direccion del canal.
 * @param value Texto de entrada.
 * @return Direccion LTR, RTL o NONE si el texto no coincide.
 */
static ship_direction_t parse_direction(
    const char* value
) {
    if (value == 0) return SHIP_DIRECTION_NONE;

    if (
        strcmp(value, "LTR") == 0 ||
        strcmp(value, "LtR") == 0 ||
        strcmp(value, "LEFT_TO_RIGHT") == 0
    ) {
        return SHIP_DIRECTION_LTR;
    }

    if (
        strcmp(value, "RTL") == 0 ||
        strcmp(value, "RtL") == 0 ||
        strcmp(value, "RIGHT_TO_LEFT") == 0
    ) {
        return SHIP_DIRECTION_RTL;
    }

    return SHIP_DIRECTION_NONE;
}

/**
 * @brief Convierte una cadena textual en una politica de flujo.
 * @param value Texto de entrada.
 * @return Politica reconocida o FLOW_TICO por defecto.
 */
static flow_policy_t parse_flow_policy(
    const char* value
) {
    if (value == 0) return FLOW_TICO;

    if (strcmp(value, "TICO") == 0) {
        return FLOW_TICO;
    }

    if (strcmp(value, "EQUIDAD") == 0) {
        return FLOW_EQUIDAD;
    }

    if (
        strcmp(value, "LETRERO_TIEMPO") == 0 ||
        strcmp(value, "LETRERODETIEMPO") == 0
    ) {
        return FLOW_LETRERO_TIEMPO;
    }

    return FLOW_TICO;
}

/**
 * @brief Lee y aplica la seccion de configuracion del canal.
 * @param root Raiz del documento JSON.
 * @param config Configuracion que se esta construyendo.
 * @return 1 si el parseo fue exitoso.
 */
static int parse_canal_config(
    const cJSON* root,
    app_config_t* config
) {
    const cJSON* canal =
        cJSON_GetObjectItemCaseSensitive(root, "canal");

    if (canal == 0) {
        return 1;
    }

    config->canal.position_count = json_get_int_or_default(
        canal,
        "position_count",
        config->canal.position_count
    );

    config->canal.max_active_ships = json_get_int_or_default(
        canal,
        "max_active_ships",
        config->canal.max_active_ships
    );

    config->canal.speed = json_get_int_or_default(
        canal,
        "speed",
        config->canal.speed
    );

    config->canal.max_crossing_time_ticks = json_get_int_or_default(
        canal,
        "max_crossing_time_ticks",
        config->canal.max_crossing_time_ticks
    );

    return 1;
}

/**
 * @brief Lee y aplica la seccion de configuracion del scheduler.
 * @param root Raiz del documento JSON.
 * @param config Configuracion que se esta construyendo.
 * @return 1 si el parseo fue exitoso.
 */
static int parse_scheduler_config(
    const cJSON* root,
    app_config_t* config
) {
    const cJSON* scheduler =
        cJSON_GetObjectItemCaseSensitive(root, "scheduler");

    if (scheduler == 0) {
        return 1;
    }

    const char* type =
        json_get_string_or_null(scheduler, "type");

    if (type != 0) {
        config->scheduler.type =
            scheduler_kind_from_string(type);
    }

    config->scheduler.rr_quantum_ticks = json_get_int_or_default(
        scheduler,
        "rr_quantum_ticks",
        config->scheduler.rr_quantum_ticks
    );

    return 1;
}

/**
 * @brief Lee y aplica la seccion de control de flujo.
 * @param root Raiz del documento JSON.
 * @param config Configuracion que se esta construyendo.
 * @return 1 si el parseo fue exitoso.
 */
static int parse_flow_control_config(
    const cJSON* root,
    app_config_t* config
) {
    const cJSON* flow =
        cJSON_GetObjectItemCaseSensitive(root, "flow_control");

    if (flow == 0) {
        return 1;
    }

    const char* policy =
        json_get_string_or_null(flow, "policy");

    if (policy != 0) {
        config->flow_control.policy =
            parse_flow_policy(policy);
    }

    config->flow_control.equidad_w = json_get_int_or_default(
        flow,
        "equidad_w",
        config->flow_control.equidad_w
    );

    config->flow_control.letrero_time_ticks =
        json_get_int_or_default(
            flow,
            "letrero_time_ticks",
            config->flow_control.letrero_time_ticks
        );

    const char* initial_direction =
        json_get_string_or_null(flow, "initial_direction");

    if (initial_direction != 0) {
        config->flow_control.initial_direction =
            parse_direction(initial_direction);
    }

    return 1;
}

/**
 * @brief Lee y aplica la seccion de simulacion.
 * @param root Raiz del documento JSON.
 * @param config Configuracion que se esta construyendo.
 * @return 1 si el parseo fue exitoso.
 */
static int read_simulation_config(
    const cJSON* root,
    app_config_t* config
) {
    const cJSON* simulation =
        cJSON_GetObjectItemCaseSensitive(root, "simulation");

    if (simulation == 0) {
        return 1;
    }

    config->simulation.tick_duration_ms =
        json_get_int_or_default(
            simulation,
            "tick_duration_ms",
            config->simulation.tick_duration_ms
        );

    if (config->simulation.tick_duration_ms < 0) {
        config->simulation.tick_duration_ms = 0;
    }

    config->simulation.random_seed =
        json_get_int_or_default(
            simulation,
            "random_seed",
            config->simulation.random_seed
        );

    return 1;
}

/**
 * @brief Lee la lista de barcos y calcula campos derivados.
 * @param root Raiz del documento JSON.
 * @param config Configuracion que se esta construyendo.
 * @return 1 si la lista fue parseada correctamente.
 */
static int parse_ships(
    const cJSON* root,
    app_config_t* config
) {
    const cJSON* ships =
        cJSON_GetObjectItemCaseSensitive(root, "ships");

    if (!cJSON_IsArray(ships)) {
        return 1;
    }

    int count = cJSON_GetArraySize(ships);

    if (count <= 0) {
        config->ships = 0;
        config->ship_count = 0;
        return 1;
    }

    config->ships = (ship_spec_t*)calloc(
        (size_t)count,
        sizeof(ship_spec_t)
    );

    if (config->ships == 0) {
        return 0;
    }

    config->ship_count = count;

    speed_multiplier_picker_t speed_picker;

    speed_multiplier_picker_init(
        &speed_picker,
        config->simulation.random_seed
    );

    for (int i = 0; i < count; i++) {
        const cJSON* item = cJSON_GetArrayItem(ships, i);

        ship_spec_t* spec = &config->ships[i];

        const char* direction =
            json_get_string_or_null(item, "direction");

        spec->direction = parse_direction(direction);

        spec->priority = json_get_int_or_default(
            item,
            "priority",
            0
        );

        spec->speed_multiplier =
            speed_multiplier_picker_pick(
                &speed_picker,
                spec->priority
            );

        spec->speed =
            config->canal.speed * spec->speed_multiplier;

        spec->arrival_time_ticks = json_get_int_or_default(
            item,
            "arrival_time_ticks",
            0
        );

        /*
        * EDF / RT:
        *
        * Todos los barcos hacen el mismo trabajo:
        *   cruzar todo el canal.
        *
        * Pero cada barco tiene distinta velocidad efectiva:
        *   speed = canal.speed * speed_multiplier
        *
        * Entonces su tiempo estimado de cruce es:
        *   C_i = ceil(position_count / speed)
        *
        * Ese C_i se usa como deadline relativo.
        * Luego ship.c calcula:
        *   abs_deadline = arrival_time_ticks + deadline_ticks
        */
        spec->deadline_ticks =
            app_config_ceil_div(
                config->canal.position_count,
                spec->speed
            );

        // validar si es menor o igual a max_crossing_time_ticks en ship_scheduler_factory.c

        /*
         * Ya no se lee wcet_ticks desde JSON.
         * La tarea del barco es cruzar el canal completo.
         */
        spec->wcet_ticks =
            config->canal.position_count;

        /*
         * EDF sí requiere period_ticks por barco.
         */
        spec->period_ticks = json_get_int_or_default(
            item,
            "period_ticks",
            0
        );
    }

    return 1;
}

/**
 * @brief Carga la configuracion de la aplicacion desde un archivo JSON.
 * @param path Ruta del archivo JSON de configuracion.
 * @param config Configuracion de salida.
 * @return 1 si la carga y validacion fueron exitosas, 0 en caso contrario.
 */
int app_config_loader_load_from_file(
    const char* path,
    app_config_t* config
) {
    if (path == 0 || config == 0) return 0;

    app_config_init_defaults(config);

    char* json_text = read_file_to_string(path);

    if (json_text == 0) {
        os_log_error("Could not read config file: %s", path);
        return 0;
    }

    cJSON* root = cJSON_Parse(json_text);

    free(json_text);

    if (root == 0) {
        os_log_error("Invalid JSON config file: %s", path);
        return 0;
    }

    int ok = 1;

    ok = ok && parse_canal_config(root, config);
    ok = ok && parse_scheduler_config(root, config);
    ok = ok && parse_flow_control_config(root, config);
    ok = ok && read_simulation_config(root, config);
    ok = ok && parse_ships(root, config);

    cJSON_Delete(root);

    if (!ok) {
        app_config_destroy(config);
        return 0;
    }

    if (!app_config_validate(config)) {
        os_log_error("Invalid app config values");
        app_config_destroy(config);
        return 0;
    }

    os_log_info(
        "Config loaded: scheduler=%s ships=%d canal_positions=%d max_active=%d canal_speed=%d max_crossing_time=%d tick_duration_ms=%d random_seed=%d",
        scheduler_kind_to_string(config->scheduler.type),
        config->ship_count,
        config->canal.position_count,
        config->canal.max_active_ships,
        config->canal.speed,
        config->canal.max_crossing_time_ticks,
        config->simulation.tick_duration_ms,
        config->simulation.random_seed
    );

    return 1;
}