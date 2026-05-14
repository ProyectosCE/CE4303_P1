#include "io/oled_canal.h"

#include "../platform/interface.h"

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

    int dir_left = (pcb->direction == DIR_LEFT);
    int bucket = priority_bucket(pcb->priority);

    if (dir_left) {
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
			int progress = (pcb->direction == DIR_RIGHT)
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

		int x = (pcb->direction == DIR_RIGHT) ? (x_min + offset) : (x_max - offset);
		int y = line_y - (OLED_SYMBOL_H / 2);
		y = clamp_int(y, 0, OLED_CANAL_HEIGHT - OLED_SYMBOL_H);

		platform_oled_draw_bitmap(x, y, OLED_SYMBOL_W, OLED_SYMBOL_H, symbol);
	}

	platform_oled_end_frame();
}
