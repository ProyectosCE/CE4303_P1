#include "io/oled_canal.h"

#include "os/os_log.h"
#include "os/os_sync.h"
#include "platform/interface.h"

#include <string.h>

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

    if (g_oled_canal_mutex_ready) {
        os_mutex_lock(&g_oled_canal_mutex);
    }

    /*
     * Etapa 2 inicial:
     * Todavía no tenemos lista detallada de barcos activos en io_snapshot_t.
     * Por ahora publicamos longitud del canal y lista vacía.
     *
     * Esto resuelve la compatibilidad con platform_esp32.cpp y telemetría.
     */
    g_last_canal_len = snapshot->position_count;
    g_last_snapshot_list.count = 0;

    if (g_oled_canal_mutex_ready) {
        os_mutex_unlock(&g_oled_canal_mutex);
    }

    platform_set_canal_direction(
        oled_canal_platform_direction(snapshot->active_direction)
    );

    /*
     * Dibujo mínimo para mantener OLED inicializada.
     * Más adelante aquí se dibujan barcos, posiciones, dirección, etc.
     */
    platform_oled_begin_frame();
    platform_oled_end_frame();

    os_log_info(
        "OLED_CANAL: tick=%d scheduler=%s flow=%s dir=%s active=%d/%d positions=%d readyL=%d readyR=%d completed=%d/%d",
        snapshot->current_tick,
        snapshot->scheduler_name,
        snapshot->flow_policy_name,
        ship_direction_to_string(snapshot->active_direction),
        snapshot->active_count,
        snapshot->max_active_ships,
        snapshot->position_count,
        snapshot->ready_left_count,
        snapshot->ready_right_count,
        snapshot->completed_count,
        snapshot->total_ships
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