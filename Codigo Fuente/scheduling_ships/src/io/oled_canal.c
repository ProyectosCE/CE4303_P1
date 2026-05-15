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

#define OLED_SYMBOL_W 8
#define OLED_SYMBOL_H 8

static int oled_inited = 0;
static int cached_canal_length = 100;

static oled_ship_snapshot_t g_oled_snapshot;
static int g_oled_has_snapshot = 0;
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



static void oled_canal_task(void* arg) {
    (void)arg;

    oled_ship_snapshot_t local;
    int has_local = 0;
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

        has_local = g_oled_has_snapshot;
        len_local = g_oled_canal_len;

        if (has_local) {
            local = g_oled_snapshot;
        }

#if defined(ARDUINO)
        if (g_oled_mutex != 0) {
            xSemaphoreGive(g_oled_mutex);
        }
#endif

        oled_canal_update_snapshot(
            len_local,
            has_local ? &local : 0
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
    int notify = 0;
    int new_has_snapshot = (ship != 0);

#if defined(ARDUINO)
    if (g_oled_mutex != 0) {
        xSemaphoreTake(g_oled_mutex, portMAX_DELAY);
    }
#endif

    if (g_oled_canal_len != canal_len ||
        g_oled_has_snapshot != new_has_snapshot) {
        notify = 1;
    }

    g_oled_canal_len = canal_len;
    g_oled_has_snapshot = new_has_snapshot;

    if (ship != 0) {
        if (!oled_snapshot_equal(&g_oled_snapshot, ship)) {
            g_oled_snapshot = *ship;
            notify = 1;
        }
    }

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

static const unsigned char* select_symbol(const oled_ship_snapshot_t* pcb) {
    if (pcb == 0) return 0;

    int DIR_LEFT_TO_RIGHT = (pcb->direction == DIR_LEFT_TO_RIGHT);
    int bucket = priority_bucket(pcb->priority);

    if (DIR_LEFT_TO_RIGHT) {
        if (bucket == 0) return k_symbol_low_left;
        if (bucket == 1) return k_symbol_mid_left;
        return k_symbol_high_left;
    }

    if (bucket == 0) return k_symbol_low_right;
    if (bucket == 1) return k_symbol_mid_right;
    return k_symbol_high_right;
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

void oled_canal_update(const canal_t* canal) {
    int len = (canal != 0) ? canal->length : cached_canal_length;

    oled_ship_snapshot_t snapshot;
    int has_snapshot = 0;

    if (canal != 0 && canal->running != 0) {
        snapshot_from_ship_thread(canal->running, &snapshot);
        has_snapshot = 1;
    }

    oled_canal_update_snapshot(
        len,
        has_snapshot ? &snapshot : 0
    );
}
void oled_canal_update_snapshot(int canal_length, const oled_ship_snapshot_t* pcb_snapshot) {
	if (!oled_inited) {
		int len = (canal_length > 0) ? canal_length : cached_canal_length;
		oled_canal_init(len);
	}

	platform_oled_begin_frame();

	int line_y = OLED_CANAL_LINE_Y;
	int line_w = OLED_CANAL_WIDTH - (OLED_CANAL_MARGIN_X * 2);
	if (line_w > 0) {
		platform_oled_draw_hline(OLED_CANAL_MARGIN_X, line_y, line_w);
	}

	const oled_ship_snapshot_t* pcb = pcb_snapshot;
	int len = (canal_length > 0) ? canal_length : cached_canal_length;

	if (pcb != 0) {
		const unsigned char* symbol = select_symbol(pcb);

		int total = total_ticks_for_pcb(pcb);
		int done = 0;
		if (pcb->canal_pos >= 0 && len > 1) {
			// Usa posición real (0..length-1) si está disponible.
			int progress = (pcb->direction == DIR_RIGHT_TO_LEFT)
				? pcb->canal_pos
				: (len - 1 - pcb->canal_pos);
			progress = clamp_int(progress, 0, len - 1);
			done = (progress * total) / (len - 1);
		} else {
			// Fallback: estima por thread.remaining_time.
			int remaining = pcb->remaining_time;
			remaining = clamp_int(remaining, 0, total);
			done = total - remaining;
		}

		int x_min = OLED_CANAL_MARGIN_X;
		int x_max = OLED_CANAL_WIDTH - OLED_CANAL_MARGIN_X - OLED_SYMBOL_W;
		if (x_max < x_min) x_max = x_min;

		int range = x_max - x_min;
		int offset = (range > 0) ? (done * range) / total : 0;

		int x = (pcb->direction == DIR_RIGHT_TO_LEFT) ? (x_min + offset) : (x_max - offset);
		int y = line_y - (OLED_SYMBOL_H / 2);
		y = clamp_int(y, 0, OLED_CANAL_HEIGHT - OLED_SYMBOL_H);

		platform_oled_draw_bitmap(x, y, OLED_SYMBOL_W, OLED_SYMBOL_H, symbol);
	}

	platform_oled_end_frame();
}
