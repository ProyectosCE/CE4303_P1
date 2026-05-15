#include "io/oled_canal.h"

#include "../platform/interface.h"


#include "os/os_log.h"
#include <ul_thread_backend.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#endif

/**
 * @file oled_canal.c
 * @brief Visualizacion del canal en pantalla OLED (128x64).
 */

#define OLED_CANAL_MARGIN_X 2
#define OLED_CANAL_LINE_Y (OLED_CANAL_HEIGHT / 2)
#define OLED_CANAL_TOP_Y 16
#define OLED_CANAL_BOTTOM_Y 48
#define OLED_CANAL_LANE_COUNT 3

#define OLED_SYMBOL_W 8
#define OLED_SYMBOL_H 8

static int oled_inited = 0;
static int cached_canal_length = 100;

static oled_canal_snapshot_list_t g_oled_snapshot_list;
static int g_oled_canal_len = 100;

static ul_thread_t g_oled_thread;
static int g_oled_thread_created = 0;

#if defined(ARDUINO)
static TaskHandle_t g_oled_task_handle = 0;
static StaticTask_t g_oled_task_tcb;

#define OLED_CANAL_TASK_STACK_WORDS \
    ((OLED_CANAL_TASK_STACK_BYTES + sizeof(StackType_t) - 1) / sizeof(StackType_t))

static StackType_t g_oled_task_stack[OLED_CANAL_TASK_STACK_WORDS];

static SemaphoreHandle_t g_oled_mutex = 0;
#endif

// Simbolos 8x8 (XBM). Cada prioridad tiene version izquierda/derecha.
// Prio 1: ( ) | Prio 2: { } | Prio 3: \ /
static const unsigned char k_symbol_low_right[8] = {
	0x30, 0x60, 0x40, 0x40, 0x40, 0x60, 0x30, 0x00
};
static const unsigned char k_symbol_low_left[8] = {
	0x0C, 0x06, 0x02, 0x02, 0x02, 0x06, 0x0C, 0x00
};

static const unsigned char k_symbol_mid_right[8] = {
	0x30, 0x60, 0x40, 0x30, 0x40, 0x60, 0x30, 0x00
};
static const unsigned char k_symbol_mid_left[8] = {
	0x0C, 0x06, 0x02, 0x0C, 0x02, 0x06, 0x0C, 0x00
};

static const unsigned char k_symbol_high_right[8] = {
	0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01, 0x00
};
static const unsigned char k_symbol_high_left[8] = {
	0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x00
};

static int clamp_int(int v, int lo, int hi) {
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}





static int oled_snapshot_equal(
    const oled_ship_snapshot_t* a,
    const oled_ship_snapshot_t* b
) {
    if (a == 0 || b == 0) return 0;

    return a->id == b->id &&
           a->direction == b->direction &&
           a->priority == b->priority &&
           a->speed == b->speed &&
           a->canal_pos == b->canal_pos &&
           a->total_time == b->total_time &&
           a->remaining_time == b->remaining_time &&
           a->quantum == b->quantum &&
           a->ship_state == b->ship_state &&
           a->thread_state == b->thread_state;
}



static int oled_snapshot_list_equal(
    const oled_canal_snapshot_list_t* a,
    const oled_canal_snapshot_list_t* b
) {
    if (a == 0 || b == 0) return 0;

    if (a->count != b->count) {
        return 0;
    }

    for (int i = 0; i < a->count; i++) {
        if (!oled_snapshot_equal(&a->ships[i], &b->ships[i])) {
            return 0;
        }
    }

    return 1;
}


void oled_canal_update_snapshot_list(
    int canal_length,
    const oled_canal_snapshot_list_t* list
) {
    if (!oled_inited) {
        int len = (canal_length > 0)
            ? canal_length
            : cached_canal_length;

        oled_canal_init(len);
    }

    int len = (canal_length > 0)
        ? canal_length
        : cached_canal_length;

    platform_oled_begin_frame();

    /*
     * Dibujar ancho físico del canal.
     */
    int line_w = OLED_CANAL_WIDTH - (OLED_CANAL_MARGIN_X * 2);

    if (line_w > 0) {
        platform_oled_draw_hline(
            OLED_CANAL_MARGIN_X,
            OLED_CANAL_TOP_Y,
            line_w
        );

        platform_oled_draw_hline(
            OLED_CANAL_MARGIN_X,
            OLED_CANAL_BOTTOM_Y,
            line_w
        );
    }

    if (list != 0) {
        int count = list->count;

        if (count < 0) {
            count = 0;
        }

        if (count > OLED_CANAL_MAX_SHIPS) {
            count = OLED_CANAL_MAX_SHIPS;
        }

        for (int i = 0; i < count; i++) {
            const oled_ship_snapshot_t* ship = &list->ships[i];

            if (ship->canal_pos < 0) {
                continue;
            }

            const unsigned char* symbol = select_symbol(ship);

            if (symbol == 0) {
                continue;
            }

            int x = oled_ship_x_from_pos(
                ship,
                len
            );

            int y = oled_ship_y_for_lane(i);

            oled_draw_speed_trail(
                ship,
                x,
                y
            );

            platform_oled_draw_bitmap(
                x,
                y,
                OLED_SYMBOL_W,
                OLED_SYMBOL_H,
                symbol
            );
        }
    }

    platform_oled_end_frame();
}



static void oled_canal_task(void* arg) {
    (void)arg;

    oled_canal_snapshot_list_t local;
    int len_local = 100;

    for (;;) {
        ul_thread_backend_sleep_until_wake();

        if (ul_thread_backend_should_stop()) {
            break;
        }

#if defined(ARDUINO)
        if (g_oled_mutex != 0) {
            xSemaphoreTake(g_oled_mutex, portMAX_DELAY);
        }
#endif

        len_local = g_oled_canal_len;
        local = g_oled_snapshot_list;

#if defined(ARDUINO)
        if (g_oled_mutex != 0) {
            xSemaphoreGive(g_oled_mutex);
        }
#endif

        oled_canal_update_snapshot_list(
            len_local,
            &local
        );
    }
}

void oled_canal_start_task(
    const oled_canal_task_config_t* config
) {
    oled_canal_init(cached_canal_length);

#if defined(ARDUINO)
    if (g_oled_mutex == 0) {
        g_oled_mutex = xSemaphoreCreateMutex();
    }
#endif

    if (g_oled_thread_created) {
        return;
    }

    int core_id = 1;
    int priority = 1;

    if (config != 0) {
        core_id = config->core_id;
        priority = config->priority;
    }

    if (core_id < 0) {
        core_id = 1;
    }

    if (priority <= 0) {
        priority = 1;
    }

#if defined(ARDUINO)
    void* stack_buffer = g_oled_task_stack;
    void* task_buffer = &g_oled_task_tcb;
#else
    void* stack_buffer = 0;
    void* task_buffer = 0;
#endif

    ul_thread_init(&g_oled_thread, 2001, priority, 0);
    g_oled_thread.entry = oled_canal_task;
    g_oled_thread.arg = 0;

    g_oled_thread_created = ul_thread_backend_create_static_pinned(
        &g_oled_thread,
        "oled",
        OLED_CANAL_TASK_STACK_BYTES,
        priority,
        core_id,
        stack_buffer,
        task_buffer
    );

    if (!g_oled_thread_created) {
        os_log("OLED: no se pudo crear task");
    }
}

void oled_canal_publish_snapshot(
    int canal_len,
    const oled_ship_snapshot_t* ship
) {
    oled_canal_snapshot_list_t list;

    list.count = 0;

    if (ship != 0) {
        list.count = 1;
        list.ships[0] = *ship;
    }

    oled_canal_publish_snapshot_list(
        canal_len,
        &list
    );
}


void oled_canal_publish_snapshot_list(
    int canal_len,
    const oled_canal_snapshot_list_t* list
) {
    int notify = 0;
    oled_canal_snapshot_list_t safe_list;

    safe_list.count = 0;

    if (list != 0) {
        safe_list = *list;

        if (safe_list.count < 0) {
            safe_list.count = 0;
        }

        if (safe_list.count > OLED_CANAL_MAX_SHIPS) {
            safe_list.count = OLED_CANAL_MAX_SHIPS;
        }
    }

#if defined(ARDUINO)
    if (g_oled_mutex != 0) {
        xSemaphoreTake(g_oled_mutex, portMAX_DELAY);
    }
#endif

    if (g_oled_canal_len != canal_len) {
        notify = 1;
    }

    if (!oled_snapshot_list_equal(&g_oled_snapshot_list, &safe_list)) {
        notify = 1;
    }

    g_oled_canal_len = canal_len;
    g_oled_snapshot_list = safe_list;

#if defined(ARDUINO)
    if (g_oled_mutex != 0) {
        xSemaphoreGive(g_oled_mutex);
    }
#endif

    if (notify && g_oled_thread_created) {
        ul_thread_backend_wake(&g_oled_thread);
    }
}



static int priority_bucket(int prio) {
	if (prio <= OLED_PRIO_LOW_MAX) return 0;
	if (prio <= OLED_PRIO_MED_MAX) return 1;
	return 2;
}

static void snapshot_from_ship_thread(
    const ship_thread_t* src,
    oled_ship_snapshot_t* dst
) {
    if (src == 0 || dst == 0) return;

    dst->id = src->ship.id;
    dst->direction = src->ship.direction;
    dst->priority = src->ship.priority;
    dst->speed = src->ship.speed;

    dst->canal_pos = src->canal_pos;

    dst->total_time = src->ship.remaining_time;
    dst->remaining_time = src->thread.remaining_time;
    dst->quantum = src->thread.quantum;

    dst->ship_state = src->ship.state;
    dst->thread_state = src->thread.state;
}

static int total_ticks_for_pcb(const oled_ship_snapshot_t* pcb) {
    if (pcb == 0) return 1;

    int total = pcb->total_time;

    if (total <= 0 && cached_canal_length > 0) {
        int speed = (pcb->speed > 0) ? pcb->speed : 1;
        total = cached_canal_length / speed;
    }

    if (total <= 0) total = 1;
    return total;
}

static const unsigned char* select_symbol(
    const oled_ship_snapshot_t* pcb
) {
    if (pcb == 0) return 0;

    int is_left_to_right =
        (pcb->direction == DIR_LEFT_TO_RIGHT);

    int bucket = priority_bucket(pcb->priority);

    if (is_left_to_right) {
        if (bucket == 0) return k_symbol_low_right;
        if (bucket == 1) return k_symbol_mid_right;
        return k_symbol_high_right;
    }

    if (bucket == 0) return k_symbol_low_left;
    if (bucket == 1) return k_symbol_mid_left;
    return k_symbol_high_left;
}

void oled_canal_init(int canal_length) {
	cached_canal_length = (canal_length > 0) ? canal_length : 100;

	platform_oled_init();
	oled_inited = 1;
}

void oled_canal_clear(void) {
	if (!oled_inited) {
		platform_oled_init();
		oled_inited = 1;
	}
	platform_oled_begin_frame();
	platform_oled_end_frame();
}

void oled_canal_update(
    const canal_t* canal
) {
    int len = (canal != 0)
        ? canal->length
        : cached_canal_length;

    oled_canal_snapshot_list_t list;
    list.count = 0;

    if (canal != 0) {
        int n = canal_active_count(canal);

        if (n > OLED_CANAL_MAX_SHIPS) {
            n = OLED_CANAL_MAX_SHIPS;
        }

        for (int i = 0; i < n; i++) {
            ship_thread_t* pcb = canal_active_at(canal, i);

            if (pcb == 0) continue;
            if (pcb->canal_pos < 0) continue;

            snapshot_from_ship_thread(
                pcb,
                &list.ships[list.count]
            );

            list.count++;
        }
    }

    oled_canal_update_snapshot_list(
        len,
        &list
    );
}





static int oled_ship_x_from_pos(
    const oled_ship_snapshot_t* ship,
    int canal_length
) {
    if (ship == 0) return OLED_CANAL_MARGIN_X;

    int len = canal_length;

    if (len <= 1) {
        len = 2;
    }

    int pos = ship->canal_pos;
    pos = clamp_int(pos, 0, len - 1);

    int x_min = OLED_CANAL_MARGIN_X;
    int x_max = OLED_CANAL_WIDTH - OLED_CANAL_MARGIN_X - OLED_SYMBOL_W;

    if (x_max < x_min) {
        x_max = x_min;
    }

    int range = x_max - x_min;

    return x_min + ((pos * range) / (len - 1));
}

static int oled_ship_y_for_lane(
    int index
) {
    int lane_count = OLED_CANAL_LANE_COUNT;

    if (lane_count <= 0) {
        lane_count = 1;
    }

    int usable_h =
        OLED_CANAL_BOTTOM_Y - OLED_CANAL_TOP_Y - OLED_SYMBOL_H;

    if (usable_h < 0) {
        usable_h = 0;
    }

    int lane = index % lane_count;
    int lane_step = (lane_count > 1)
        ? usable_h / (lane_count - 1)
        : 0;

    int y = OLED_CANAL_TOP_Y + (lane * lane_step);

    return clamp_int(
        y,
        0,
        OLED_CANAL_HEIGHT - OLED_SYMBOL_H
    );
}

static void oled_draw_speed_trail(
    const oled_ship_snapshot_t* ship,
    int x,
    int y
) {
    if (ship == 0) return;

    int speed = ship->speed;

    if (speed <= 1) {
        return;
    }

    if (speed > 4) {
        speed = 4;
    }

    int center_y = y + (OLED_SYMBOL_H / 2);

    for (int k = 1; k < speed; k++) {
        int trail_x;

        if (ship->direction == DIR_LEFT_TO_RIGHT) {
            trail_x = x - (k * 4);
        } else {
            trail_x = x + OLED_SYMBOL_W + (k * 4);
        }

        if (trail_x >= OLED_CANAL_MARGIN_X &&
            trail_x < OLED_CANAL_WIDTH - OLED_CANAL_MARGIN_X) {

            platform_oled_draw_hline(
                trail_x,
                center_y,
                2
            );
        }
    }
}


void oled_canal_update_snapshot(
    int canal_length,
    const oled_ship_snapshot_t* pcb_snapshot
) {
    oled_canal_snapshot_list_t list;

    list.count = 0;

    if (pcb_snapshot != 0) {
        list.count = 1;
        list.ships[0] = *pcb_snapshot;
    }

    oled_canal_update_snapshot_list(
        canal_length,
        &list
    );
}