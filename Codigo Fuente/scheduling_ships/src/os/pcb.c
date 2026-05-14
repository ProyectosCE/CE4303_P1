#include "pcb.h"

pcb_t pcb_create(const ship_t* ship, int arrival_time, int deadline) {
    pcb_t p;

    ul_thread_init(
        &p.thread,
        ship->id,
        ship->priority,
        ship->remaining_time
    );

    p.ship = *ship;

    p.remaining_time = ship->remaining_time;
    p.state = (ul_thread_state_t)STATE_WAITING;
    p.ship.state = STATE_WAITING;

    p.arrival_time = arrival_time;
    p.deadline = deadline;

    p.wcet_ticks = ship->remaining_time;
    p.period_ticks = deadline;
    p.abs_deadline = 0;

    p.quantum = 0;

    p.canal_pos = -1;
    p.canal_ctx = 0;

    p.last_move_result = 0;
    p.blocked_by_id = -1;

#if defined(ARDUINO)
    p.task_handle = 0;
    p.core_id = 1;
#endif

    return p;
}