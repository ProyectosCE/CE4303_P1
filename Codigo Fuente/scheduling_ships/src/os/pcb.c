#include "os/ship_thread.h"

ship_thread_t pcb_create(
    const ship_t* ship,
    int arrival_time_ticks,
    int deadline_ticks
) {
    ship_thread_t p;

    ul_thread_init(
        &p.thread,
        ship->id,
        ship->priority,
        ship->remaining_time
    );

    p.ship = *ship;

    p.thread.remaining_time = ship->remaining_time;
    p.thread.state = UL_THREAD_WAITING;
    p.ship.state = STATE_WAITING;

    p.thread.arrival_time = arrival_time_ticks;
    p.thread.deadline = deadline_ticks;

    p.thread.wcet_ticks = ship->remaining_time;
    p.thread.period_ticks = deadline_ticks;
    p.thread.abs_deadline = 0;

    p.thread.quantum = 0;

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