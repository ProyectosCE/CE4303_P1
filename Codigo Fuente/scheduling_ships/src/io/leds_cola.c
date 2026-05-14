#include "io/leds_cola.h"

#include "../platform/interface.h"

static int leds_inited = 0;

void leds_cola_init(void) {
	if (leds_inited) return;
	platform_leds_init();
	leds_inited = 1;
}

void leds_cola_update_counts(
    int left_count,
    int right_count
) {
    if (left_count < 0) left_count = 0;
    if (right_count < 0) right_count = 0;

    /*
     * Aquí dejá la misma lógica que ya tenías para encender LEDs,
     * pero en vez de usar queue_left->size y queue_right->size,
     * usá left_count y right_count.
     */
}
