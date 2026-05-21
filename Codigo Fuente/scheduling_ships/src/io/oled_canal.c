#include "io/oled_canal.h"

#include "os/os_log.h"
#include "os/os_sync.h"
#include "platform/interface.h"

#include <stdio.h>
#include <string.h>

#define OLED_CANAL_X0 2
#define OLED_CANAL_X1 125
#define OLED_CANAL_Y 34

static os_mutex_t g_oled_canal_mutex;
static int g_oled_canal_mutex_ready = 0;
static int g_oled_canal_initialized = 0;

static int g_last_canal_len = 0;
static oled_canal_snapshot_list_t g_last_snapshot_list;

static void oled_canal_init_mutex_once(void) {
    if (g_oled_canal_mutex_ready) {
        return;
    }

    if (os_mutex_init(&g_oled_canal_mutex)) {
        g_oled_canal_mutex_ready = 1;
    }
}

static int oled_canal_platform_direction(
    ship_direction_t direction
) {
    if (direction == SHIP_DIRECTION_LTR) {
        return 0;
    }

    if (direction == SHIP_DIRECTION_RTL) {
        return 1;
    }

    return -1;
}

static int oled_map_canal_pos_to_x(
    int canal_pos,
    int position_count
) {
    if (position_count <= 1) {
        return OLED_CANAL_X0;
    }

    if (canal_pos < 0) {
        canal_pos = 0;
    }

    if (canal_pos >= position_count) {
        canal_pos = position_count - 1;
    }

    int width = OLED_CANAL_X1 - OLED_CANAL_X0;

    /*
     * Invertido a propósito:
     *
     * canal_pos = position_count - 1 -> izquierda OLED
     * canal_pos = 0                  -> derecha OLED
     *
     * Así:
     * LtR: 127,126,125... se ve izquierda -> derecha
     * RtL: 0,1,2... se ve derecha -> izquierda
     */
    return OLED_CANAL_X0 +
        ((position_count - 1 - canal_pos) * width) /
        (position_count - 1);
}


static const unsigned char OLED_TRIANGLE_UP_7X7[] = {
    0x08,
    0x1C,
    0x3E,
    0x7F,
    0x7F,
    0x7F,
    0x7F
};

static void oled_draw_filled_up_triangle_7x7(
    int x,
    int y
) {
    platform_oled_draw_bitmap(
        x,
        y,
        7,
        7,
        OLED_TRIANGLE_UP_7X7
    );
}

static void oled_draw_ship_marker(
    const oled_ship_snapshot_t* ship,
    int position_count
) {
    if (ship == 0) return;

    int x = oled_map_canal_pos_to_x(
        ship->canal_pos,
        position_count
    );

    int y = OLED_CANAL_Y;

    /*
    * Prioridad:
    * 1 = cuadro vacío 7x7
    * 2 = cuadro lleno 7x7
    * 3 = triángulo lleno 7x7 con punta hacia arriba
    */
    if (ship->priority == 1) {
        platform_oled_draw_frame(x - 3, y - 10, 7, 7);
    } else if (ship->priority == 2) {
        platform_oled_draw_box(x - 3, y - 10, 7, 7);
    } else if (ship->priority == 3) {
        oled_draw_filled_up_triangle_7x7(x - 3, y - 10);
    } else {
        platform_oled_draw_frame(x - 3, y - 10, 7, 7);
        platform_oled_draw_box(x - 1, y - 8, 3, 3);
    }

    /*
     * Dirección:
     * LtR -> >
     * RtL -> <
     */
    if (ship->direction == SHIP_DIRECTION_LTR) {
        platform_oled_draw_text(x - 2, y + 10, ">");
    } else if (ship->direction == SHIP_DIRECTION_RTL) {
        platform_oled_draw_text(x - 2, y + 10, "<");
    }

    /*
     * Id pequeño arriba.
     */
    char id_text[8];
    snprintf(id_text, sizeof(id_text), "%d", ship->id);
    platform_oled_draw_text(x - 2, y - 12, id_text);
}

static void oled_draw_canal_scene(
    const canal_oled_snapshot_t* snapshot
) {
    char line[32];

    platform_oled_begin_frame();

    snprintf(
        line,
        sizeof(line),
        "L:%d R:%d A:%d",
        snapshot->ready_left_count,
        snapshot->ready_right_count,
        snapshot->active_count
    );

    platform_oled_draw_text(0, 8, line);

    platform_oled_draw_hline(
        OLED_CANAL_X0,
        OLED_CANAL_Y,
        OLED_CANAL_X1 - OLED_CANAL_X0
    );

    platform_oled_draw_vline(OLED_CANAL_X0, OLED_CANAL_Y - 3, 7);
    platform_oled_draw_vline(OLED_CANAL_X1, OLED_CANAL_Y - 3, 7);

    for (int i = 0; i < snapshot->active_ships.count; i++) {
        oled_draw_ship_marker(
            &snapshot->active_ships.ships[i],
            snapshot->position_count
        );
    }

        const char* scheduler_name = snapshot->scheduler_name != 0 ? snapshot->scheduler_name : "?";
    snprintf(
        line,
        sizeof(line),
        "t:%d %s",
        snapshot->current_tick,
        scheduler_name
    );
    
    platform_oled_draw_text(0, 63, line);

    platform_oled_end_frame();
}

void oled_canal_init(void) {
    if (g_oled_canal_initialized) {
        return;
    }

    oled_canal_init_mutex_once();

    if (g_oled_canal_mutex_ready) {
        os_mutex_lock(&g_oled_canal_mutex);
    }

    g_last_canal_len = 0;
    memset(&g_last_snapshot_list, 0, sizeof(g_last_snapshot_list));

    if (g_oled_canal_mutex_ready) {
        os_mutex_unlock(&g_oled_canal_mutex);
    }

    platform_oled_init();

    g_oled_canal_initialized = 1;

    os_log_info("OLED_CANAL: initialized");
}

void oled_canal_update(
    const canal_oled_snapshot_t* snapshot
) {
    if (snapshot == 0) return;

    oled_canal_init();

    canal_oled_snapshot_t safe = *snapshot;

    if (safe.active_ships.count < 0) {
        safe.active_ships.count = 0;
    }

    if (safe.active_ships.count > OLED_CANAL_MAX_SHIPS) {
        safe.active_ships.count = OLED_CANAL_MAX_SHIPS;
    }

    if (safe.position_count <= 0) {
        safe.position_count = 1;
    }

    if (safe.scheduler_name == 0) {
        safe.scheduler_name = "?";
    }

    if (safe.flow_policy_name == 0) {
        safe.flow_policy_name = "?";
    }

    if (g_oled_canal_mutex_ready) {
        os_mutex_lock(&g_oled_canal_mutex);
    }

    g_last_canal_len = safe.position_count;
    g_last_snapshot_list = safe.active_ships;

    if (g_oled_canal_mutex_ready) {
        os_mutex_unlock(&g_oled_canal_mutex);
    }

    platform_set_canal_direction(
        oled_canal_platform_direction(safe.active_direction)
    );

    oled_draw_canal_scene(&safe);

    os_log_info(
        "OLED_CANAL: tick=%d scheduler=%s flow=%s dir=%s active=%d/%d positions=%d readyL=%d readyR=%d completed=%d/%d ships_on_oled=%d",
        safe.current_tick,
        safe.scheduler_name,
        safe.flow_policy_name,
        ship_direction_to_string(safe.active_direction),
        safe.active_count,
        safe.max_active_ships,
        safe.position_count,
        safe.ready_left_count,
        safe.ready_right_count,
        safe.completed_count,
        safe.total_ships,
        safe.active_ships.count
    );
}

int oled_canal_get_last_snapshot_list(
    int* canal_len_out,
    oled_canal_snapshot_list_t* list_out
) {
    if (canal_len_out == 0 || list_out == 0) {
        return -1;
    }

    oled_canal_init_mutex_once();

    if (g_oled_canal_mutex_ready) {
        os_mutex_lock(&g_oled_canal_mutex);
    }

    *canal_len_out = g_last_canal_len;
    *list_out = g_last_snapshot_list;

    if (g_oled_canal_mutex_ready) {
        os_mutex_unlock(&g_oled_canal_mutex);
    }

    return 0;
}