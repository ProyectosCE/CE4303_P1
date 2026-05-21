#ifndef IO_LEDS_COLA_H
#define IO_LEDS_COLA_H

#include "io/io_snapshot.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Snapshot compatible con plataforma.
 *
 * priority[i]:
 *   0 = apagado
 *   1 = verde
 *   2 = naranja
 *   3 = morado
 */
typedef struct {
    int priority[LEDS_COLA_MAX_POS];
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