#include "leds_cola.h"

#include "../platform/interface.h"

static int leds_inited = 0;

static int clamp_int(int v, int lo, int hi) {
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

static int map_priority_to_duty(int prio, int min_prio, int max_prio) {
	if (max_prio <= min_prio) {
		return LEDS_COLA_DUTY_MAX;
	}

	int range = max_prio - min_prio;
	int duty_range = LEDS_COLA_DUTY_MAX - LEDS_COLA_DUTY_MIN;
	int duty = LEDS_COLA_DUTY_MIN + ((prio - min_prio) * duty_range) / range;
	return clamp_int(duty, LEDS_COLA_DUTY_MIN, LEDS_COLA_DUTY_MAX);
}

static void apply_queue_leds(const queue_t* q, int base, int min_prio, int max_prio) {
	int visible = (q->size < LEDS_COLA_LEDS_PER_DIR) ? q->size : LEDS_COLA_LEDS_PER_DIR;

	for (int i = 0; i < LEDS_COLA_LEDS_PER_DIR; i++) {
		int duty = 0;
		if (i < visible) {
			int idx = (q->front + i) % MAX_SHIPS;
			pcb_t* p = q->data[idx];
			if (p != 0) {
				duty = map_priority_to_duty(p->ship.priority, min_prio, max_prio);
			}
		}
		platform_leds_set(base + i, duty);
	}
}

void leds_cola_init(void) {
	if (leds_inited) return;
	platform_leds_init();
	leds_cola_clear();
	leds_inited = 1;
}

void leds_cola_clear(void) {
	for (int i = 0; i < LEDS_COLA_TOTAL; i++) {
		platform_leds_set(i, 0);
	}
}

void leds_cola_update_from_queues(const queue_t* left, const queue_t* right) {
	if (!leds_inited) {
		leds_cola_init();
	}

	if (left == 0 || right == 0) {
		leds_cola_clear();
		return;
	}

	int any = 0;
	int min_prio = 0;
	int max_prio = 0;

	for (int i = 0; i < left->size; i++) {
		int idx = (left->front + i) % MAX_SHIPS;
		pcb_t* p = left->data[idx];
		if (p == 0) continue;
		int prio = p->ship.priority;
		if (!any) {
			min_prio = prio;
			max_prio = prio;
			any = 1;
		} else {
			if (prio < min_prio) min_prio = prio;
			if (prio > max_prio) max_prio = prio;
		}
	}

	for (int i = 0; i < right->size; i++) {
		int idx = (right->front + i) % MAX_SHIPS;
		pcb_t* p = right->data[idx];
		if (p == 0) continue;
		int prio = p->ship.priority;
		if (!any) {
			min_prio = prio;
			max_prio = prio;
			any = 1;
		} else {
			if (prio < min_prio) min_prio = prio;
			if (prio > max_prio) max_prio = prio;
		}
	}

	if (!any) {
		leds_cola_clear();
		return;
	}

	apply_queue_leds(left, 0, min_prio, max_prio);
	apply_queue_leds(right, LEDS_COLA_LEDS_PER_DIR, min_prio, max_prio);
}
