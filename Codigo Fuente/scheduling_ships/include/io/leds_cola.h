#ifndef IO_LEDS_COLA_H
#define IO_LEDS_COLA_H

#include "io/io_snapshot.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef LEDS_COLA_MAX_POS
#define LEDS_COLA_MAX_POS 4
#endif

/*
 * Snapshot compatible con platform_esp32.cpp.
 * Cada pwm[i] se manda luego a platform_leds_set().
 *
 * En ESP32, platform_leds_set() interpreta el valor como prioridad/color:
 *   0 = apagado
 *   1 = verde
 *   2 = amarillo
 *   3 = rojo
 *   4+ = blanco
 */
typedef struct {
    int pwm[LEDS_COLA_MAX_POS];
} leds_cola_snapshot_t;

void leds_cola_init(void);

void leds_cola_update(
    const cola_leds_snapshot_t* snapshot
);

int leds_cola_get_snapshots(
    leds_cola_snapshot_t* left_out,
    leds_cola_snapshot_t* right_out
);

#ifdef __cplusplus
}
#endif

#endif