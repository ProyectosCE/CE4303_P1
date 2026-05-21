#include "io/io_serial_comm.h"

#include "os/os_log.h"
#include "platform/interface.h"

#include "cJSON.h"

#include <stdio.h>
#include <string.h>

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

static const char* io_serial_comm_safe_string(
    const char* text
) {
    return text != 0 ? text : "";
}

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

static const char* io_serial_comm_extract_json_payload(
    const char* line
) {
    if (line == 0) {
        return 0;
    }

    if (strncmp(line, "@CMD ", 5) == 0) {
        return line + 5;
    }

    if (strncmp(line, "@STATE ", 7) == 0) {
        return 0;
    }

    if (line[0] == '{') {
        return line;
    }

    return 0;
}

static void io_serial_comm_write_ack(
    const char* status,
    const char* message
) {
    char line[256];

    snprintf(
        line,
        sizeof(line),
        "@ACK {\"type\":\"ack\",\"status\":\"%s\",\"message\":\"%s\"}",
        status != 0 ? status : "ok",
        message != 0 ? message : ""
    );

    (void)platform_serialcomm_write_line(line);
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

    cJSON* type = cJSON_GetObjectItem(root, "type");

    if (!cJSON_IsString(type) || type->valuestring == 0) {
        cJSON_Delete(root);

        io_serial_comm_write_ack(
            "error",
            "missing_type"
        );
        return;
    }

    if (strcmp(type->valuestring, "ping") == 0) {
        cJSON_Delete(root);

        (void)platform_serialcomm_write_line(
            "@ACK {\"type\":\"pong\",\"status\":\"ok\"}"
        );
        return;
    }

    /*
     * Futuro:
     * La UI Python podrá enviar:
     *
     *   @CMD {"type":"add_random_ship"}
     *
     * Por ahora se recibe y se responde, pero no modifica el scheduler
     * hasta que agreguemos la API segura en app/scheduler.
     */
    if (strcmp(type->valuestring, "add_random_ship") == 0) {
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

void io_serial_comm_init(void) {
    if (g_io_serial_comm_initialized) {
        return;
    }

    platform_serialcomm_init();

    g_io_serial_comm_initialized = 1;

    os_log_info("SERIAL_COMM: initialized");
}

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