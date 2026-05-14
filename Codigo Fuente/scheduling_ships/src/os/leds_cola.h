#ifndef LEDS_COLA_H
#define LEDS_COLA_H

#include "os/queue.h"

// LED count defaults (per direction) can be overridden at build time.
#ifndef LEDS_COLA_LEDS_PER_DIR
#define LEDS_COLA_LEDS_PER_DIR MAX_SHIPS
#endif

#define LEDS_COLA_TOTAL (LEDS_COLA_LEDS_PER_DIR * 2)

#ifndef LEDS_COLA_DUTY_MIN
#define LEDS_COLA_DUTY_MIN 20
#endif

#ifndef LEDS_COLA_DUTY_MAX
#define LEDS_COLA_DUTY_MAX 255
#endif

// Init PWM-backed LEDs for queue visualization.
void leds_cola_init(void);

// Update LED PWM based on priorities in both queues.
void leds_cola_update_from_queues(const queue_t* left, const queue_t* right);

// Turn off all queue LEDs.
void leds_cola_clear(void);

#endif
