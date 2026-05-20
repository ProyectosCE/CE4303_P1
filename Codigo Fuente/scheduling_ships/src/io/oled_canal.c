#include "io/oled_canal.h"

#include "os/os_log.h"

void oled_canal_init(void) {
    os_log_info("OLED_CANAL: initialized");
}

void oled_canal_update(
    const canal_oled_snapshot_t* snapshot
) {
    if (snapshot == 0) return;

    /*
     * Etapa 2:
     * Por ahora se imprime.
     * Luego aquí se dibuja en OLED real.
     */
    os_log_info(
        "OLED_CANAL: tick=%d scheduler=%s flow=%s dir=%s active=%d/%d positions=%d readyL=%d readyR=%d completed=%d/%d",
        snapshot->current_tick,
        snapshot->scheduler_name,
        snapshot->flow_policy_name,
        ship_direction_to_string(snapshot->active_direction),
        snapshot->active_count,
        snapshot->max_active_ships,
        snapshot->position_count,
        snapshot->ready_left_count,
        snapshot->ready_right_count,
        snapshot->completed_count,
        snapshot->total_ships
    );
}