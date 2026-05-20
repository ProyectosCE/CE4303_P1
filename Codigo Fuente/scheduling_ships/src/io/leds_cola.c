#include "io/leds_cola.h"

#include "os/os_log.h"

void leds_cola_init(void) {
    os_log_info("LEDS_COLA: initialized");
}

void leds_cola_update(
    const cola_leds_snapshot_t* snapshot
) {
    if (snapshot == 0) return;

    /*
     * Etapa 2:
     * Por ahora se imprime.
     * Luego aquí se conectan LEDs reales.
     */
    os_log_info(
        "LEDS_COLA: left=%d right=%d active=%d blocked=%d completed=%d/%d direction=%s",
        snapshot->ready_left_count,
        snapshot->ready_right_count,
        snapshot->active_count,
        snapshot->blocked_count,
        snapshot->completed_count,
        snapshot->total_ships,
        ship_direction_to_string(snapshot->active_direction)
    );
}