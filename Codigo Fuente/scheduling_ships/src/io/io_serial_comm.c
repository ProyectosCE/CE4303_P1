#include "io/io_serial_comm.h"

#include "os/os_log.h"
#include "platform/interface.h"
#include "os/app.h"

#include "cJSON.h"

#include <stdio.h>
#include <string.h>

/**
 * @file io_serial_comm.c
 * @brief Comunicación serial para UI/CLI: snapshots JSON y manejo de comandos.
 *
 * Este módulo serializa snapshots del estado en JSON (prefijo `@STATE`) y
 * procesa comandos JSON recibidos por serial (prefijo `@CMD` o JSON puro).
 * Responde con ACKs normalizados y mantiene compatibilidad con esquemas
 * anteriores. Todos los envíos/recepciones se realizan vía `platform_serialcomm`.
 */

#ifndef IO_SERIAL_COMM_LINE_MAX
#define IO_SERIAL_COMM_LINE_MAX 2048
#endif

#ifndef IO_SERIAL_COMM_CMD_MAX
#define IO_SERIAL_COMM_CMD_MAX 512
#endif

static char g_io_serial_comm_line[IO_SERIAL_COMM_LINE_MAX];
static char g_io_serial_comm_cmd[IO_SERIAL_COMM_CMD_MAX];

static int g_io_serial_comm_initialized = 0;
static unsigned long g_io_serial_comm_seq = 0;

/**
 * @brief Devuelve una cadena segura para usar en JSON.
 *
 * Si `text` es NULL se retorna una cadena vacía en su lugar. Esto evita
 * comprobaciones repetidas al construir objetos JSON.
 *
 * @param text Cadena de entrada (puede ser NULL).
 * @return const char* Cadena garantizada no-NULL.
 */

static const char* io_serial_comm_safe_string(
    const char* text
) {
    return text != 0 ? text : "";
}

/**
 * @brief Añade un array de enteros al objeto JSON `parent` bajo la clave `name`.
 *
 * Protege contra entradas inválidas y contra fallos de memoria en cJSON.
 *
 * @param parent Objeto JSON padre donde se añadirá el array.
 * @param name Nombre de la propiedad a añadir.
 * @param values Puntero al array de enteros.
 * @param count Número de elementos en `values`.
 */

static void io_serial_comm_add_int_array(
    cJSON* parent,
    const char* name,
    const int* values,
    int count
) {
    if (parent == 0 || name == 0 || values == 0 || count < 0) {
        return;
    }

    cJSON* array = cJSON_CreateArray();

    if (array == 0) {
        return;
    }

    for (int i = 0; i < count; i++) {
        cJSON_AddItemToArray(
            array,
            cJSON_CreateNumber(values[i])
        );
    }

    cJSON_AddItemToObject(
        parent,
        name,
        array
    );
}

/**
 * @brief Añade la lista de barcos (`oled_canal_snapshot_list_t`) como array JSON.
 *
 * Cada elemento incluye campos relevantes: id, dirección (numérica y texto),
 * prioridad, velocidad y posición dentro del canal.
 *
 * @param parent Objeto JSON padre.
 * @param list Puntero a la lista de snapshots de barcos.
 */

static void io_serial_comm_add_ships_array(
    cJSON* parent,
    const oled_canal_snapshot_list_t* list
) {
    if (parent == 0 || list == 0) {
        return;
    }

    cJSON* array = cJSON_CreateArray();

    if (array == 0) {
        return;
    }

    int count = list->count;

    if (count < 0) {
        count = 0;
    }

    if (count > OLED_CANAL_MAX_SHIPS) {
        count = OLED_CANAL_MAX_SHIPS;
    }

    for (int i = 0; i < count; i++) {
        const oled_ship_snapshot_t* ship = &list->ships[i];

        cJSON* item = cJSON_CreateObject();

        if (item == 0) {
            continue;
        }

        cJSON_AddNumberToObject(item, "id", ship->id);
        cJSON_AddNumberToObject(item, "dir", (int)ship->direction);
        cJSON_AddStringToObject(
            item,
            "dirText",
            ship_direction_to_string(ship->direction)
        );
        cJSON_AddNumberToObject(item, "priority", ship->priority);
        cJSON_AddNumberToObject(item, "speed", ship->speed);
        cJSON_AddNumberToObject(item, "pos", ship->canal_pos);

        cJSON_AddItemToArray(array, item);
    }

    cJSON_AddItemToObject(parent, "ships", array);
}

/**
 * @brief Construye un objeto cJSON que representa el snapshot completo.
 *
 * El objeto incluye metadatos (tipo, seq, intrusion), el estado de las colas
 * y un objeto `canal` con información detallada y la lista de barcos.
 *
 * @param snapshot Puntero al snapshot de entrada.
 * @return cJSON* Objeto cJSON construido (debe ser liberado por el llamador), o NULL en error.
 */

static cJSON* io_serial_comm_build_snapshot_json(
    const io_snapshot_t* snapshot
) {
    if (snapshot == 0) {
        return 0;
    }

    const cola_leds_snapshot_t* leds = &snapshot->cola_leds;
    const canal_oled_snapshot_t* canal = &snapshot->canal_oled;

    cJSON* root = cJSON_CreateObject();

    if (root == 0) {
        return 0;
    }

    cJSON_AddStringToObject(root, "type", "snapshot");
    cJSON_AddNumberToObject(root, "seq", (double)(++g_io_serial_comm_seq));
    cJSON_AddNumberToObject(root, "intrusion", snapshot->intrusion_active);

    /*
     * Dirección actual del canal.
     */
    cJSON_AddNumberToObject(root, "canDir", (int)canal->active_direction);
    cJSON_AddStringToObject(
        root,
        "canDirText",
        ship_direction_to_string(canal->active_direction)
    );

    cJSON* queues = cJSON_CreateObject();

    if (queues != 0) {
        cJSON_AddNumberToObject(
            queues,
            "readyLeft",
            leds->ready_left_count
        );

        cJSON_AddNumberToObject(
            queues,
            "readyRight",
            leds->ready_right_count
        );

        io_serial_comm_add_int_array(
            queues,
            "leftPriorities",
            leds->left_priorities,
            LEDS_COLA_MAX_POS
        );

        io_serial_comm_add_int_array(
            queues,
            "rightPriorities",
            leds->right_priorities,
            LEDS_COLA_MAX_POS
        );

        cJSON_AddItemToObject(root, "queues", queues);
    }

    cJSON* canal_json = cJSON_CreateObject();

    if (canal_json != 0) {
        cJSON_AddNumberToObject(
            canal_json,
            "tick",
            canal->current_tick
        );

        cJSON_AddStringToObject(
            canal_json,
            "scheduler",
            io_serial_comm_safe_string(canal->scheduler_name)
        );

        cJSON_AddStringToObject(
            canal_json,
            "flow",
            io_serial_comm_safe_string(canal->flow_policy_name)
        );

        cJSON_AddNumberToObject(
            canal_json,
            "activeDirection",
            (int)canal->active_direction
        );

        cJSON_AddStringToObject(
            canal_json,
            "activeDirectionText",
            ship_direction_to_string(canal->active_direction)
        );

        cJSON_AddNumberToObject(
            canal_json,
            "activeCount",
            canal->active_count
        );

        cJSON_AddNumberToObject(
            canal_json,
            "maxActiveShips",
            canal->max_active_ships
        );

        cJSON_AddNumberToObject(
            canal_json,
            "positionCount",
            canal->position_count
        );

        cJSON_AddNumberToObject(
            canal_json,
            "readyLeft",
            canal->ready_left_count
        );

        cJSON_AddNumberToObject(
            canal_json,
            "readyRight",
            canal->ready_right_count
        );

        cJSON_AddNumberToObject(
            canal_json,
            "completed",
            canal->completed_count
        );

        cJSON_AddNumberToObject(
            canal_json,
            "totalShips",
            canal->total_ships
        );

        cJSON_AddNumberToObject(
            canal_json,
            "intrusion",
            canal->intrusion_active
        );

        io_serial_comm_add_ships_array(
            canal_json,
            &canal->active_ships
        );

        cJSON_AddItemToObject(root, "canal", canal_json);
    }

    return root;
}

/**
 * @brief Serializa y envía por la interfaz serial un snapshot completo.
 *
 * Construye el JSON (sin formato) y lo envía con el prefijo `@STATE `. Si el
 * resultado excede el buffer se registrará una advertencia.
 *
 * @param snapshot Snapshot a enviar.
 */

static void io_serial_comm_send_snapshot(
    const io_snapshot_t* snapshot
) {
    cJSON* root =
        io_serial_comm_build_snapshot_json(snapshot);

    if (root == 0) {
        return;
    }

    char* json = cJSON_PrintUnformatted(root);

    if (json == 0) {
        cJSON_Delete(root);
        return;
    }

    int n = snprintf(
        g_io_serial_comm_line,
        sizeof(g_io_serial_comm_line),
        "@STATE %s",
        json
    );

    if (n > 0 && n < (int)sizeof(g_io_serial_comm_line)) {
        (void)platform_serialcomm_write_line(g_io_serial_comm_line);
    } else {
        os_log_warn("SERIAL_COMM: snapshot JSON too large");
    }

    cJSON_free(json);
    cJSON_Delete(root);
}

/**
 * @brief Extrae la porción JSON de una línea recibida por serial.
 *
 * Acepta formatos: `@CMD {...}`, `@ CMD {...}`, ignora `@STATE ...` y también
 * acepta JSON crudo que comience con '{'. Devuelve NULL si la línea no debe
 * procesarse como comando.
 *
 * @param line Línea completa recibida desde serial.
 * @return const char* Puntero al inicio del JSON dentro de la línea, o NULL.
 */

static const char* io_serial_comm_extract_json_payload(
    const char* line
) {
    if (line == 0) {
        return 0;
    }

    /*
     * Formato principal:
     *   @CMD {...}
     */
    if (strncmp(line, "@CMD ", 5) == 0) {
        return line + 5;
    }

    /*
     * Formato tolerante pedido:
     *   @ CMD {...}
     */
    if (strncmp(line, "@ CMD ", 6) == 0) {
        return line + 6;
    }

    /*
     * No procesar nuestros propios estados.
     */
    if (strncmp(line, "@STATE ", 7) == 0) {
        return 0;
    }

    /*
     * También aceptamos JSON puro para pruebas.
     */
    if (line[0] == '{') {
        return line;
    }

    return 0;
}

/**
 * @brief Envía un ACK genérico por la interfaz serial.
 *
 * Formatea un JSON corto con campos `type`, `status` y `message` y lo envía
 * con el prefijo `@ACK `.
 *
 * @param status Estado textual (por ejemplo "ok" o "error").
 * @param message Mensaje opcional de detalle.
 */

static void io_serial_comm_write_ack(
    const char* status,
    const char* message
) {
    char line[256];

    snprintf(
/**
 * @brief Obtiene el nombre del comando desde el objeto JSON.
 *
 * Se busca primero la clave `command` y, por compatibilidad, la clave `type`.
 *
 * @param root Objeto cJSON parseado.
 * @return const char* Nombre del comando o NULL si no se encuentra.
 */

        line,
        sizeof(line),
        "@ACK {\"type\":\"ack\",\"status\":\"%s\",\"message\":\"%s\"}",
        status != 0 ? status : "ok",
        message != 0 ? message : ""
    );

    (void)platform_serialcomm_write_line(line);
}


static const char* io_serial_comm_get_command_name(
    cJSON* root
) {
    if (root == 0) {
        return 0;
    }

    /*
     * Preferido:
     *   {"command":"newBarco"}
     */
    cJSON* command = cJSON_GetObjectItem(root, "command");

    if (cJSON_IsString(command) && command->valuestring != 0) {
        return command->valuestring;
    }

    /*
     * Compatible con el esquema anterior:
     *   {"type":"newBarco"}
     */
    cJSON* type = cJSON_GetObjectItem(root, "type");

    if (cJSON_IsString(type) && type->valuestring != 0) {
        return type->valuestring;
    }

    return 0;
}

/**
 * @brief Parsea el texto de dirección "LTR"/"RTL" a la enumeración interna.
 *
 * @param text Texto que representa dirección.
 * @param direction_out Puntero donde se almacenará el valor convertido.
 * @return int 1 si se pudo convertir, 0 si el texto no es válido.
 */

static int io_serial_comm_parse_direction_text(
    const char* text,
    int* direction_out
) {
    if (text == 0 || direction_out == 0) {
        return 0;
    }

    if (strcmp(text, "LTR") == 0) {
        *direction_out = (int)SHIP_DIRECTION_LTR;
        return 1;
    }

    if (strcmp(text, "RTL") == 0) {
        *direction_out = (int)SHIP_DIRECTION_RTL;
        return 1;
    }

    return 0;
}

/**
 * @brief Obtiene un entero requerido de un objeto JSON verificando su presencia.
 *
 * Retorna 1 y escribe en `value_out` si el campo existe y es numérico, 0 en caso contrario.
 *
 * @param root Objeto JSON.
 * @param name Nombre del campo esperado.
 * @param value_out Puntero donde se almacenará el entero extraído.
 * @return int 1 si el campo existe y es numérico, 0 en caso contrario.
 */

static int io_serial_comm_get_required_int(
    cJSON* root,
    const char* name,
    int* value_out
) {
    if (root == 0 || name == 0 || value_out == 0) {
        return 0;
    }

    cJSON* item = cJSON_GetObjectItem(root, name);

    if (!cJSON_IsNumber(item)) {
        return 0;
    }

    *value_out = item->valueint;

    return 1;
}

/**
 * @brief Envía un ACK detallado para el comando `newBarco` incluyendo parámetros.
 *
 * Incluye `direction`, `directionValue`, `priority` y `period_ticks` en la respuesta.
 */

static void io_serial_comm_write_new_barco_ack(
    const char* status,
    const char* message,
    const char* direction_text,
    int direction,
    int priority,
    int period_ticks
) {
    char line[384];

    snprintf(
        line,
        sizeof(line),
        "@ACK {\"type\":\"ack\",\"command\":\"newBarco\",\"status\":\"%s\",\"message\":\"%s\",\"direction\":\"%s\",\"directionValue\":%d,\"priority\":%d,\"period_ticks\":%d}",
        status != 0 ? status : "ok",
        message != 0 ? message : "",
        direction_text != 0 ? direction_text : "",
        direction,
        priority,
        period_ticks
    );

    (void)platform_serialcomm_write_line(line);
}

/**
 * @brief Maneja el comando `newBarco`: valida parámetros y solicita creación.
 *
 * Valida `direction` (LTR/RTL), `priority` (1..3) y `period_ticks` (>0). En caso
 * de éxito solicita la creación al `app` y responde con un ACK indicando el id.
 * En caso de error responde con ACKs de error específicos.
 *
 * @param root Objeto JSON del comando `newBarco`.
 */

static void io_serial_comm_handle_new_barco_command(
    cJSON* root
) {
    if (root == 0) {
        io_serial_comm_write_ack(
            "error",
            "invalid_newBarco_payload"
        );
        return;
    }

    cJSON* direction_json =
/**
 * @brief Procesa un JSON de comando recibido por serial.
 *
 * Enruta según el nombre del comando: `ping`, `shutdown`/`stop`/`close`,
 * `newBarco`, y mantiene compatibilidad con `add_random_ship`.
 * Responde siempre con un ACK apropiado.
 *
 * @param json_text Texto JSON a procesar.
 */

        cJSON_GetObjectItem(root, "direction");

    if (
        !cJSON_IsString(direction_json) ||
        direction_json->valuestring == 0
    ) {
        io_serial_comm_write_ack(
            "error",
            "newBarco_missing_direction"
        );
        return;
    }

    int direction = 0;

    if (
        !io_serial_comm_parse_direction_text(
            direction_json->valuestring,
            &direction
        )
    ) {
        io_serial_comm_write_ack(
            "error",
            "newBarco_invalid_direction"
        );
        return;
    }

    int priority = 0;

    if (
        !io_serial_comm_get_required_int(
            root,
            "priority",
            &priority
        )
    ) {
        io_serial_comm_write_ack(
            "error",
            "newBarco_missing_priority"
        );
        return;
    }

    if (priority < 1 || priority > 3) {
        io_serial_comm_write_ack(
            "error",
            "newBarco_invalid_priority"
        );
        return;
    }

    int period_ticks = 0;

    if (
        !io_serial_comm_get_required_int(
            root,
            "period_ticks",
            &period_ticks
        )
    ) {
        io_serial_comm_write_ack(
            "error",
            "newBarco_missing_period_ticks"
        );
        return;
    }

    if (period_ticks <= 0) {
        io_serial_comm_write_ack(
            "error",
            "newBarco_invalid_period_ticks"
        );
        return;
    }

    int new_ship_id = -1;

    if (
        !app_request_new_ship(
            (ship_direction_t)direction,
            priority,
            period_ticks,
            &new_ship_id
        )
    ) {
        io_serial_comm_write_new_barco_ack(
            "error",
            "newBarco_create_failed",
            direction_json->valuestring,
            direction,
            priority,
            period_ticks
        );

        return;
    }

    os_log_info(
        "SERIAL_COMM: newBarco created id=%d direction=%s priority=%d period_ticks=%d",
        new_ship_id,
        direction_json->valuestring,
        priority,
        period_ticks
    );

    char ack_msg[96];

    snprintf(
        ack_msg,
        sizeof(ack_msg),
        "newBarco_created_id_%d",
        new_ship_id
    );

    io_serial_comm_write_new_barco_ack(
        "created",
        ack_msg,
        direction_json->valuestring,
        direction,
        priority,
        period_ticks
    );
}



static void io_serial_comm_handle_command_json(
    const char* json_text
) {
    if (json_text == 0) {
        return;
    }

    cJSON* root = cJSON_Parse(json_text);

    if (root == 0) {
        io_serial_comm_write_ack(
            "error",
            "invalid_json"
        );
        return;
    }

    const char* command_name =
        io_serial_comm_get_command_name(root);

    if (command_name == 0) {
        cJSON_Delete(root);

        io_serial_comm_write_ack(
            "error",
            "missing_command"
        );
        return;
    }

    if (strcmp(command_name, "ping") == 0) {
        cJSON_Delete(root);

        (void)platform_serialcomm_write_line(
            "@ACK {\"type\":\"pong\",\"status\":\"ok\"}"
        );
        return;
    }


    if (
        strcmp(command_name, "shutdown") == 0 ||
        strcmp(command_name, "stop") == 0 ||
        strcmp(command_name, "close") == 0
    ) {
        int ok = app_request_shutdown();

        cJSON_Delete(root);

        if (ok) {
            (void)platform_serialcomm_write_line(
                "@ACK {\"type\":\"ack\",\"command\":\"shutdown\",\"status\":\"ok\",\"message\":\"shutdown_requested\"}"
            );
        } else {
            (void)platform_serialcomm_write_line(
                "@ACK {\"type\":\"ack\",\"command\":\"shutdown\",\"status\":\"error\",\"message\":\"shutdown_failed\"}"
            );
        }

        return;
    }


    if (strcmp(command_name, "newBarco") == 0) {
        io_serial_comm_handle_new_barco_command(root);
        cJSON_Delete(root);
        return;
    }

    /*
     * Se mantiene compatibilidad con el comando viejo.
     */
    if (strcmp(command_name, "add_random_ship") == 0) {
        cJSON_Delete(root);

        io_serial_comm_write_ack(
            "unsupported",
            "add_random_ship_not_implemented_yet"
        );
        return;
    }

    cJSON_Delete(root);

    io_serial_comm_write_ack(
        "error",
        "unknown_command"
    );
}

/**
 * @brief Lee líneas disponibles de la interfaz serial y procesa hasta 4 comandos.
 *
 * Limitamos el número de iteraciones a 4 para evitar bloquear excesivamente la
 * tarea de E/S. Usa buffers globales para ahorrar stack.
 */

static void io_serial_comm_poll_commands(void) {
    /*
     * Procesamos varias líneas disponibles para que la UI no se quede atrás.
     * Usamos el buffer global para no gastar stack del io_task.
     */
    for (int i = 0; i < 4; i++) {
        int got =
            platform_serialcomm_read_line(
                g_io_serial_comm_cmd,
                sizeof(g_io_serial_comm_cmd)
            );

        if (got <= 0) {
            return;
        }

        const char* json_payload =
            io_serial_comm_extract_json_payload(
                g_io_serial_comm_cmd
            );

        if (json_payload == 0) {
            continue;
        }

        io_serial_comm_handle_command_json(json_payload);
    }
}

/**
 * @brief Inicializa la capa de comunicación serial (idempotente).
 *
 * Llama a `platform_serialcomm_init` y marca la inicialización interna.
 */

void io_serial_comm_init(void) {
    if (g_io_serial_comm_initialized) {
        return;
    }

    platform_serialcomm_init();

    g_io_serial_comm_initialized = 1;

    os_log_info("SERIAL_COMM: initialized");
}

/**
 * @brief Envía el snapshot actual y procesa comandos pendientes.
 *
 * Esta función debe llamarse periódicamente desde la tarea de E/S. Envía el
 * snapshot recibido y procesa hasta varias líneas de comandos de la UI.
 *
 * @param snapshot Puntero al snapshot que será enviado por serial.
 */

void io_serial_comm_update(
    const io_snapshot_t* snapshot
) {
    if (snapshot == 0) {
        return;
    }

    io_serial_comm_init();

    io_serial_comm_send_snapshot(snapshot);
    io_serial_comm_poll_commands();
}