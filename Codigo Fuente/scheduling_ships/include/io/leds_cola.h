#ifndef IO_LEDS_COLA_H
#define IO_LEDS_COLA_H

#include "io/io_snapshot.h"

void leds_cola_init(void);

void leds_cola_update(
    const cola_leds_snapshot_t* snapshot
);

#endif