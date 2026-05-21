#include "os/scheduler/ship_scheduler.h"
#include "os/os_log.h"

#include <stdlib.h>
#include "platform/interface.h"


static int ship_scheduler_detect_collision(
    ship_scheduler_t* scheduler
);

static void ship_scheduler_handle_collision(
    ship_scheduler_t* scheduler,
    ship_t* ship_a,
    ship_t* ship_b,
    int position
);

static int ship_scheduler_is_hard_rt_ship(
    const ship_t* ship
);

static int ship_scheduler_has_active_hard_rt_ship(
    const ship_scheduler_t* scheduler
);

static int ship_scheduler_preempt_all_for_hard_rt_ship(
    ship_scheduler_t* scheduler,
    const ship_t* hard_rt_ship
);

static void ship_scheduler_move_arrivals_to_ready(
    ship_scheduler_t* scheduler
);

static void ship_scheduler_prepare_active_ships_for_tick(
    ship_scheduler_t* scheduler
);

static void ship_scheduler_activate_active_ships(
    ship_scheduler_t* scheduler
);

static void ship_scheduler_apply_preemption(
    ship_scheduler_t* scheduler
);

static void ship_scheduler_requeue_preempted_ship(
    ship_scheduler_t* scheduler,
    ship_t* ship
);

static void ship_scheduler_requeue_aborted_ship(
    ship_scheduler_t* scheduler,
    ship_t* ship
);

static int ship_scheduler_abort_active_ships_for_intrusion(
    ship_scheduler_t* scheduler
);

static void ship_scheduler_update_flow(
    ship_scheduler_t* scheduler
);

static void ship_scheduler_log_global_ship_work(
    ship_scheduler_t* scheduler
);

static int ship_scheduler_admit_next_ship(
    ship_scheduler_t* scheduler
);

static int ship_scheduler_active_max_speed(
    const ship_scheduler_t* scheduler
);

static void ship_scheduler_notify_active_tick(
    ship_scheduler_t* scheduler
);

int ship_scheduler_init(
    ship_scheduler_t* scheduler,
    scheduler_kind_t kind,
    const scheduler_ops_t* ops,
    int rr_quantum_ticks,
    int canal_position_count,
    int canal_max_active_ships,
    flow_policy_t flow_policy,
    int equidad_w,
    int letrero_time_ticks,
    ship_direction_t initial_flow_direction
) {
    if (scheduler == 0 || ops == 0) return 0;

    scheduler->current_tick = -1;
    scheduler->next_ship_id = 1;

    scheduler->kind = kind;
    scheduler->preemptive = ops->preemptive;
    scheduler->rr_quantum_ticks = rr_quantum_ticks;

    scheduler->ops = ops;

    scheduler->total_ships = 0;
    scheduler->completed_ships = 0;

    scheduler->intrusion_active = 0;
    scheduler->intrusion_abort_count = 0;

    ship_queue_init(&scheduler->all_ships);
    ship_queue_init(&scheduler->waiting_arrival_queue);
    ship_queue_init(&scheduler->ready_left_queue);
    ship_queue_init(&scheduler->ready_right_queue);

    ul_sched_config_t sched_config;
    sched_config.rr_quantum_ticks = rr_quantum_ticks;

    ul_thread_scheduler_init(
        &scheduler->policy_engine,
        scheduler_kind_to_ul_policy(kind),
        &sched_config
    );

    if (
        !canal_init(
            &scheduler->canal,
            canal_position_count,
            canal_max_active_ships
        )
    ) {
        return 0;
    }

    if (
        !flow_control_init(
            &scheduler->flow_control,
            flow_policy,
            equidad_w,
            letrero_time_ticks,
            initial_flow_direction
        )
    ) {
        canal_destroy(&scheduler->canal);
        return 0;
    }

    os_log_info(
        "Scheduler initialized: %s preemptive=%d",
        scheduler_kind_to_string(kind),
        scheduler->preemptive
    );

    return 1;
}

void ship_scheduler_destroy(ship_scheduler_t* scheduler) {
    if (scheduler == 0) return;

    /*
     * Las colas ready/waiting solo liberan nodos.
     */
    ship_queue_clear(&scheduler->waiting_arrival_queue);
    ship_queue_clear(&scheduler->ready_left_queue);
    ship_queue_clear(&scheduler->ready_right_queue);

    /*
     * all_ships es la cola dueña de los ship_t*.
     */
    ship_queue_node_t* current = scheduler->all_ships.head;

    while (current != 0) {
        ship_queue_node_t* next = current->next;

        if (current->ship != 0) {
            free(current->ship);
        }

        current = next;
    }

    ship_queue_clear(&scheduler->all_ships);

    canal_destroy(&scheduler->canal);
}

int ship_scheduler_generate_ship_id(ship_scheduler_t* scheduler) {
    if (scheduler == 0) return 0;

    int id = scheduler->next_ship_id;
    scheduler->next_ship_id++;

    return id;
}

int ship_scheduler_add_ship_from_spec(
    ship_scheduler_t* scheduler,
    const ship_spec_t* spec
) {
    if (scheduler == 0 || spec == 0) return 0;
    if (!ship_spec_validate(spec)) return 0;

    ship_t* ship = (ship_t*)calloc(1u, sizeof(ship_t));

    if (ship == 0) {
        return 0;
    }

    int id = ship_scheduler_generate_ship_id(scheduler);

    if (!ship_init_from_spec(ship, spec, id)) {
        free(ship);
        return 0;
    }

    if (!ship_queue_push_back(&scheduler->all_ships, ship)) {
        free(ship);
        return 0;
    }

    if (!ship_queue_push_back(&scheduler->waiting_arrival_queue, ship)) {
        ship_queue_remove(&scheduler->all_ships, ship);
        free(ship);
        return 0;
    }

    scheduler->total_ships++;

    os_log_tick_event(
    scheduler->current_tick,
    "SHIP_CREATED",
    "id=%d direction=%s arrival=%d wcet=%d priority=%d speed_multiplier=%d effective_speed=%d deadline=%d abs_deadline=%d",
    ship->id,
    ship_direction_to_string(ship->spec.direction),
    ship->spec.arrival_time_ticks,
    ship->spec.wcet_ticks,
    ship->spec.priority,
    ship->spec.speed_multiplier,
    ship->spec.speed,
    ship->thread.deadline,
    ship->thread.abs_deadline
    );

    return 1;
}



static void ship_scheduler_handle_collision(
    ship_scheduler_t* scheduler,
    ship_t* ship_a,
    ship_t* ship_b,
    int position
) {
    if (scheduler == 0 || ship_a == 0 || ship_b == 0) {
        return;
    }

    os_log_tick_event(
        scheduler->current_tick,
        "CANAL_COLLISION_FATAL",
        "ship_a=%d ship_b=%d position=%d dir_a=%s dir_b=%s",
        ship_a->id,
        ship_b->id,
        position,
        ship_direction_to_string(ship_a->spec.direction),
        ship_direction_to_string(ship_b->spec.direction)
    );

    platform_signal_collision_error(
        ship_a->id,
        ship_b->id,
        position
    );
}

static int ship_scheduler_detect_collision(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) {
        return 0;
    }

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* a = scheduler->canal.active_ships[i];

        if (a == 0) {
            continue;
        }

        if (
            a->state != SHIP_IN_CANAL &&
            a->state != SHIP_BLOCKED_BY_POSITION
        ) {
            continue;
        }

        if (!canal_is_valid_position(&scheduler->canal, a->position_index)) {
            continue;
        }

        for (int j = i + 1; j < scheduler->canal.max_active_ships; j++) {
            ship_t* b = scheduler->canal.active_ships[j];

            if (b == 0) {
                continue;
            }

            if (
                b->state != SHIP_IN_CANAL &&
                b->state != SHIP_BLOCKED_BY_POSITION
            ) {
                continue;
            }

            if (!canal_is_valid_position(&scheduler->canal, b->position_index)) {
                continue;
            }

            if (a->position_index == b->position_index) {
                ship_scheduler_handle_collision(
                    scheduler,
                    a,
                    b,
                    a->position_index
                );

                return 1;
            }

            if (
                scheduler->canal.positions[a->position_index].occupied_by != 0 &&
                scheduler->canal.positions[a->position_index].occupied_by != a
            ) {
                ship_t* other =
                    scheduler->canal.positions[a->position_index].occupied_by;

                ship_scheduler_handle_collision(
                    scheduler,
                    a,
                    other,
                    a->position_index
                );

                return 1;
            }


        }
    }

    return 0;
}



int ship_scheduler_tick(ship_scheduler_t* scheduler) {
    if (scheduler == 0) return 0;

    scheduler->current_tick++;

    /*
     * 1. Llegan nuevos barcos.
     */
    ship_scheduler_move_arrivals_to_ready(scheduler);

    if (scheduler->intrusion_active) {
        if (scheduler->canal.active_count > 0) {
            ship_scheduler_abort_active_ships_for_intrusion(scheduler);
        }

        canal_update_active_direction_if_empty(&scheduler->canal);

        os_log_tick_event(
            scheduler->current_tick,
            "INTRUSION_HOLD",
            "readyL=%d readyR=%d active=%d",
            ship_queue_size(&scheduler->ready_left_queue),
            ship_queue_size(&scheduler->ready_right_queue),
            scheduler->canal.active_count
        );

        ship_scheduler_log_global_ship_work(scheduler);

        return 1;
    }

    /*
     * 2. Preempción inmediata por llegada de un barco más urgente.
     *
     * Esto es lo que hace que EDF/SRTN sean realmente apropiativos:
     * si un barco listo tiene deadline más cercano o menor remaining time,
     * se saca al activo antes de que consuma acciones de este tick.
     */
    ship_scheduler_apply_preemption(scheduler);

    /*
     * 3. Preparar y ejecutar activos.
     */
    ship_scheduler_prepare_active_ships_for_tick(scheduler);
    ship_scheduler_activate_active_ships(scheduler);

    if (ship_scheduler_detect_collision(scheduler)) {
        return 0;
    }

    /*
     * 4. Hook polimórfico.
     * RR descuenta quantum aquí.
     * EDF/SRTN no hacen nada.
     */
    ship_scheduler_notify_active_tick(scheduler);

    /*
     * 5. Segunda preempción.
     * Esto mantiene RR funcionando, porque RR marca preempción
     * después del tick de quantum.
     */
    ship_scheduler_apply_preemption(scheduler);

    if (ship_scheduler_detect_collision(scheduler)) {
        return 0;
    }

    canal_update_active_direction_if_empty(&scheduler->canal);

    ship_scheduler_update_flow(scheduler);
    ship_scheduler_admit_next_ship(scheduler);

    if (ship_scheduler_detect_collision(scheduler)) {
        return 0;
    }

    ship_scheduler_log_global_ship_work(scheduler);

    return 1;
}

int ship_scheduler_run(ship_scheduler_t* scheduler, int max_ticks) {
    if (scheduler == 0) return 0;

    int ticks = 0;

    while (!ship_scheduler_is_done(scheduler)) {
        if (max_ticks > 0 && ticks >= max_ticks) {
            os_log_warn("Max ticks reached: %d", max_ticks);
            break;
        }

        if (!ship_scheduler_tick(scheduler)) {
            return 0;
        }

        ticks++;
    }

    os_log_info(
        "Simulation finished at tick=%d completed=%d/%d",
        scheduler->current_tick,
        scheduler->completed_ships,
        scheduler->total_ships
    );

    return 1;
}

int ship_scheduler_is_done(const ship_scheduler_t* scheduler) {
    if (scheduler == 0) return 1;

    return (
        scheduler->total_ships > 0 &&
        scheduler->completed_ships >= scheduler->total_ships
    );
}

ship_queue_t* ship_scheduler_get_ready_queue_for_direction(
    ship_scheduler_t* scheduler,
    ship_direction_t direction
) {
    if (scheduler == 0) return 0;

    if (direction == SHIP_DIRECTION_LTR) {
        return &scheduler->ready_left_queue;
    }

    if (direction == SHIP_DIRECTION_RTL) {
        return &scheduler->ready_right_queue;
    }

    return 0;
}

void ship_scheduler_set_intrusion_active(
    ship_scheduler_t* scheduler,
    int active
) {
    if (scheduler == 0) return;

    int normalized = active ? 1 : 0;

    if (scheduler->intrusion_active == normalized) {
        return;
    }

    scheduler->intrusion_active = normalized;

    os_log_tick_event(
        scheduler->current_tick,
        normalized
            ? "INTRUSION_ACTIVE"
            : "INTRUSION_CLEAR",
        "active=%d",
        normalized
    );

    if (normalized) {
        ship_scheduler_abort_active_ships_for_intrusion(scheduler);
    }
}

static void ship_scheduler_move_arrivals_to_ready(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return;

    ship_queue_node_t* current = scheduler->waiting_arrival_queue.head;

    while (current != 0) {
        ship_queue_node_t* next = current->next;
        ship_t* ship = current->ship;

        if (
            ship != 0 &&
            ship->spec.arrival_time_ticks <= scheduler->current_tick
        ) {
            ship_queue_remove(&scheduler->waiting_arrival_queue, ship);
            ship_mark_ready(ship);

            ship_queue_t* ready_queue =
                ship_scheduler_get_ready_queue_for_direction(
                    scheduler,
                    ship->spec.direction
                );

            if (ready_queue != 0) {
                ship_queue_push_back(ready_queue, ship);

                os_log_tick_event(
                    scheduler->current_tick,
                    "SHIP_ARRIVED",
                    "id=%d direction=%s",
                    ship->id,
                    ship_direction_to_string(ship->spec.direction)
                );
            }
        }

        current = next;
    }
}

static void ship_scheduler_prepare_active_ships_for_tick(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* ship = scheduler->canal.active_ships[i];

        if (ship != 0) {
            ship_task_prepare_tick(ship);
        }
    }
}

static int ship_scheduler_active_max_speed(
    const ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return 0;

    int max_speed = 0;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        const ship_t* ship = scheduler->canal.active_ships[i];

        if (ship != 0 && ship->spec.speed > max_speed) {
            max_speed = ship->spec.speed;
        }
    }

    return max_speed;
}

static void ship_scheduler_handle_step_result(
    ship_scheduler_t* scheduler,
    ship_t* ship,
    ship_step_result_t result
) {
    if (scheduler == 0 || ship == 0) return;

    if (
        result == SHIP_STEP_MOVED ||
        result == SHIP_STEP_PREEMPT_REQUESTED
    ) {
        if (scheduler->ops->on_ship_moved != 0) {
            scheduler->ops->on_ship_moved(scheduler, ship);
        }

        os_log_tick_event(
            scheduler->current_tick,
            "SHIP_MOVED",
            "id=%d pos=%d remaining=%d wcet=%d",
            ship->id,
            ship->position_index,
            ship->thread.remaining_time,
            ship->thread.wcet_ticks
        );
    }

    if (result == SHIP_STEP_BLOCKED) {
        os_log_tick_event(
            scheduler->current_tick,
            "SHIP_BLOCKED",
            "id=%d waiting_for=%d",
            ship->id,
            ship->waiting_for_position
        );
    }

    if (
        result == SHIP_STEP_EXITED ||
        result == SHIP_STEP_DONE
    ) {
        scheduler->completed_ships++;

        os_log_tick_event(
            scheduler->current_tick,
            "SHIP_FINISHED",
            "id=%d completed=%d/%d",
            ship->id,
            scheduler->completed_ships,
            scheduler->total_ships
        );
    }
}

static void ship_scheduler_activate_active_ships(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return;

    int max_speed = ship_scheduler_active_max_speed(scheduler);

    for (int round = 0; round < max_speed; round++) {
        if (scheduler->canal.active_direction == SHIP_DIRECTION_LTR) {
            for (
                int pos = 0;
                pos < scheduler->canal.position_count;
                pos++
            ) {
                ship_t* ship =
                    scheduler->canal.positions[pos].occupied_by;

                if (ship == 0) continue;

                ship_step_result_t result =
                    ship_task_step(
                        &scheduler->canal,
                        ship,
                        scheduler->current_tick
                    );

                ship_scheduler_handle_step_result(
                    scheduler,
                    ship,
                    result
                );
            }
        } else if (
            scheduler->canal.active_direction == SHIP_DIRECTION_RTL
        ) {
            for (
                int pos = scheduler->canal.position_count - 1;
                pos >= 0;
                pos--
            ) {
                ship_t* ship =
                    scheduler->canal.positions[pos].occupied_by;

                if (ship == 0) continue;

                ship_step_result_t result =
                    ship_task_step(
                        &scheduler->canal,
                        ship,
                        scheduler->current_tick
                    );

                ship_scheduler_handle_step_result(
                    scheduler,
                    ship,
                    result
                );
            }
        }
    }
}



static int ship_scheduler_is_hard_rt_ship(
    const ship_t* ship
) {
    return (
        ship != 0 &&
        ship->spec.priority == 3
    );
}

static int ship_scheduler_has_active_hard_rt_ship(
    const ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return 0;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        const ship_t* ship = scheduler->canal.active_ships[i];

        if (ship_scheduler_is_hard_rt_ship(ship)) {
            return 1;
        }
    }

    return 0;
}

static int ship_scheduler_preempt_all_for_hard_rt_ship(
    ship_scheduler_t* scheduler,
    const ship_t* hard_rt_ship
) {
    if (scheduler == 0 || hard_rt_ship == 0) return 0;

    if (!ship_scheduler_is_hard_rt_ship(hard_rt_ship)) {
        return 0;
    }

    int preempted = 0;

    /*
     * El barco priority 3 debe entrar solo.
     * Todo barco activo normal se preempta y vuelve a su ready queue.
     */
    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* victim = scheduler->canal.active_ships[i];

        if (victim == 0) {
            continue;
        }

        /*
         * No debería pasar porque hard_rt_ship viene de ready queue,
         * pero se deja la protección.
         */
        if (victim == hard_rt_ship) {
            continue;
        }

        /*
         * Si ya hay un priority 3 activo, no lo tocamos.
         * Un priority 3 activo es inmune.
         */
        if (ship_scheduler_is_hard_rt_ship(victim)) {
            continue;
        }

        if (!canal_preempt_ship(&scheduler->canal, victim)) {
            continue;
        }

        os_log_tick_event(
            scheduler->current_tick,
            "HARD_RT_CANAL_PREEMPTED",
            "rt_id=%d victim_id=%d victim_direction=%s remaining=%d",
            hard_rt_ship->id,
            victim->id,
            ship_direction_to_string(victim->spec.direction),
            victim->thread.remaining_time
        );

        ship_scheduler_requeue_preempted_ship(scheduler, victim);
        preempted++;

        /*
         * canal_preempt_ship puede modificar active_ships.
         * Reiniciamos búsqueda para evitar saltarnos slots.
         */
        i = -1;
    }

    canal_update_active_direction_if_empty(&scheduler->canal);

    if (preempted > 0) {
        os_log_tick_event(
            scheduler->current_tick,
            "HARD_RT_CANAL_EMPTIED",
            "rt_id=%d preempted=%d",
            hard_rt_ship->id,
            preempted
        );
    }

    return preempted;
}



static void ship_scheduler_apply_preemption(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return;

    /*
     * Hard RT:
     * Si hay un priority 3 activo, nadie puede preemptarlo
     * ni alterar el canal hasta que salga.
     */
    if (ship_scheduler_has_active_hard_rt_ship(scheduler)) {
        return;
    }

    if (!scheduler->preemptive) return;
    if (scheduler->ops == 0) return;
    if (scheduler->ops->choose_preemption_victim == 0) return;

    while (1) {
        ship_t* victim =
            scheduler->ops->choose_preemption_victim(scheduler);

        if (victim == 0) {
            break;
        }

        /*
         * Protección extra:
         * aunque un scheduler devuelva por error un priority 3,
         * no se permite preemptarlo.
         */
        if (ship_scheduler_is_hard_rt_ship(victim)) {
            os_log_tick_event(
                scheduler->current_tick,
                "HARD_RT_PREEMPTION_BLOCKED",
                "id=%d direction=%s",
                victim->id,
                ship_direction_to_string(victim->spec.direction)
            );

            break;
        }

        if (!canal_preempt_ship(&scheduler->canal, victim)) {
            break;
        }

        os_log_tick_event(
            scheduler->current_tick,
            "SHIP_PREEMPTED",
            "id=%d direction=%s remaining=%d",
            victim->id,
            ship_direction_to_string(victim->spec.direction),
            victim->thread.remaining_time
        );

        ship_scheduler_requeue_preempted_ship(scheduler, victim);
    }
}

static void ship_scheduler_requeue_preempted_ship(
    ship_scheduler_t* scheduler,
    ship_t* ship
) {
    if (scheduler == 0 || ship == 0) return;

    ship_queue_t* queue =
        ship_scheduler_get_ready_queue_for_direction(
            scheduler,
            ship->spec.direction
        );

    if (queue == 0) return;

    ship_mark_ready(ship);
    ship_queue_push_back(queue, ship);
}

static void ship_scheduler_requeue_aborted_ship(
    ship_scheduler_t* scheduler,
    ship_t* ship
) {
    if (scheduler == 0 || ship == 0) return;

    ship_queue_t* queue =
        ship_scheduler_get_ready_queue_for_direction(
            scheduler,
            ship->spec.direction
        );

    if (queue == 0) return;

    /*
     * La intrusión reinicia completamente el cruce del barco.
     * Es como si el barco volviera a generarse para intentar cruzar otra vez.
     */
    ship_reset_runtime_state(ship);

    /*
     * No vuelve a waiting_arrival_queue, porque el barco ya llegó al sistema.
     * Vuelve directamente a READY.
     */
    ship_mark_ready(ship);

    /*
     * Para EDF:
     * el nuevo intento necesita nuevo arrival lógico y nuevo deadline absoluto.
     */
    ship->thread.arrival_time = scheduler->current_tick;
    ship->thread.abs_deadline =
        scheduler->current_tick + ship->thread.deadline;

    ship_queue_push_back(queue, ship);
}

static int ship_scheduler_abort_active_ships_for_intrusion(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return 0;

    int aborted = 0;

    /*
     * Primero limpiamos todas las posiciones físicas del canal.
     */
    for (int pos = 0; pos < scheduler->canal.position_count; pos++) {
        scheduler->canal.positions[pos].occupied_by = 0;
    }

    /*
     * Luego sacamos todos los barcos activos y los reencolamos.
     */
    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* ship = scheduler->canal.active_ships[i];

        if (ship == 0) {
            continue;
        }

        os_log_tick_event(
            scheduler->current_tick,
            "SHIP_ABORTED_BY_INTRUSION",
            "id=%d direction=%s old_pos=%d remaining=%d",
            ship->id,
            ship_direction_to_string(ship->spec.direction),
            ship->position_index,
            ship->thread.remaining_time
        );

        scheduler->canal.active_ships[i] = 0;
        aborted++;

        ship_scheduler_requeue_aborted_ship(scheduler, ship);
    }

    scheduler->canal.active_count = 0;
    scheduler->canal.active_direction = SHIP_DIRECTION_NONE;

    if (aborted > 0) {
        scheduler->intrusion_abort_count += aborted;

        os_log_tick_event(
            scheduler->current_tick,
            "CANAL_CLEARED_BY_INTRUSION",
            "aborted=%d total_aborted=%d",
            aborted,
            scheduler->intrusion_abort_count
        );
    }

    return aborted;
}

static void ship_scheduler_update_flow(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return;

    flow_control_context_t ctx;

    ctx.current_tick = scheduler->current_tick;
    ctx.canal_active_direction = scheduler->canal.active_direction;
    ctx.canal_active_count = scheduler->canal.active_count;

    ctx.ready_ltr_count =
        ship_queue_size(&scheduler->ready_left_queue);

    ctx.ready_rtl_count =
        ship_queue_size(&scheduler->ready_right_queue);

    ctx.ready_ltr_front =
        ship_queue_peek_front(&scheduler->ready_left_queue);

    ctx.ready_rtl_front =
        ship_queue_peek_front(&scheduler->ready_right_queue);

    flow_control_update(&scheduler->flow_control, &ctx);

    os_log_tick_event(
        scheduler->current_tick,
        "FLOW_ALLOWED",
        "direction=%s gate=%s",
        ship_direction_to_string(
            flow_control_get_allowed_direction(
                &scheduler->flow_control
            )
        ),
        flow_gate_state_to_string(scheduler->flow_control.gate_state)
    );
}

static int ship_scheduler_admit_next_ship(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return 0;

    if (scheduler->intrusion_active) {
        return 0;
    }

    if (scheduler->ops == 0 || scheduler->ops->select_next == 0) return 0;

    ship_direction_t allowed_direction =
        flow_control_get_allowed_direction(&scheduler->flow_control);

    if (allowed_direction == SHIP_DIRECTION_NONE) {
        return 0;
    }

    ship_queue_t* ready_queue =
        ship_scheduler_get_ready_queue_for_direction(
            scheduler,
            allowed_direction
        );

    if (ready_queue == 0 || ship_queue_is_empty(ready_queue)) {
        return 0;
    }

    int attempts = ship_queue_size(ready_queue);

    while (attempts-- > 0 && !ship_queue_is_empty(ready_queue)) {
        ship_t* selected = scheduler->ops->select_next(
            scheduler,
            ready_queue
        );

        if (selected == 0) {
            return 0;
        }


                /*
         * Hard RT:
         * El priority 3 NO salta la cola.
         * Pero si el scheduler ya lo seleccionó, debe entrar solo.
         */
        if (ship_scheduler_is_hard_rt_ship(selected)) {
            if (ship_scheduler_has_active_hard_rt_ship(scheduler)) {
                /*
                 * Ya hay un priority 3 ejecutándose.
                 * Este nuevo RT vuelve a ready y espera.
                 */
                ship_queue_push_back(ready_queue, selected);
                return 0;
            }

            if (scheduler->canal.active_count > 0) {
                ship_scheduler_preempt_all_for_hard_rt_ship(
                    scheduler,
                    selected
                );
            }

            /*
             * Si por alguna razón el canal no quedó vacío,
             * no se admite el priority 3.
             */
            if (scheduler->canal.active_count > 0) {
                ship_queue_push_back(ready_queue, selected);
                return 0;
            }

            scheduler->flow_control.flow_direction =
                selected->spec.direction;

            scheduler->flow_control.allowed_direction =
                selected->spec.direction;

            scheduler->flow_control.gate_state =
                FLOW_GATE_OPEN;
        } else {
            /*
             * Mientras un priority 3 está activo, no entra nadie más.
             * Esto garantiza duración determinística del RT.
             */
            if (ship_scheduler_has_active_hard_rt_ship(scheduler)) {
                ship_queue_push_back(ready_queue, selected);
                return 0;
            }
        }


        if (!canal_can_admit(&scheduler->canal, selected)) {
            ship_queue_push_back(ready_queue, selected);
            continue;
        }

        if (
            !canal_admit_ship(
                &scheduler->canal,
                selected,
                scheduler->current_tick
            )
        ) {
            ship_queue_push_back(ready_queue, selected);
            continue;
        }

        if (scheduler->ops->on_ship_admitted != 0) {
            scheduler->ops->on_ship_admitted(scheduler, selected);
        }

        flow_control_on_ship_admitted(
            &scheduler->flow_control,
            selected->spec.direction
        );

        os_log_tick_event(
            scheduler->current_tick,
            "SHIP_ADMITTED",
            "id=%d direction=%s pos=%d",
            selected->id,
            ship_direction_to_string(selected->spec.direction),
            selected->position_index
        );

        return 1;
    }

    return 0;
}

static void ship_scheduler_log_global_ship_work(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return;

    for (ship_queue_node_t* node = scheduler->all_ships.head;
         node != 0;
         node = node->next) {
        ship_t* ship = node->ship;

        if (ship == 0) {
            continue;
        }

        os_log_tick_event(
            scheduler->current_tick,
            "SHIP_WORK",
            "id=%d state=%s pos=%d remaining=%d wcet=%d quantum=%d",
            ship->id,
            ship_state_to_string(ship->state),
            ship->position_index,
            ship->thread.remaining_time,
            ship->thread.wcet_ticks,
            ship->thread.quantum
        );
    }
}

static void ship_scheduler_notify_active_tick(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) return;
    if (scheduler->ops == 0) return;
    if (scheduler->ops->on_tick == 0) return;

    for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
        ship_t* ship = scheduler->canal.active_ships[i];

        if (ship == 0) continue;

        /*
         * Hard RT:
         * no quantum, no aging, no hook apropiativo.
         */
        if (ship_scheduler_is_hard_rt_ship(ship)) {
            continue;
        }

        scheduler->ops->on_tick(scheduler, ship);
    }
}
void ship_scheduler_clear_for_shutdown(
    ship_scheduler_t* scheduler
) {
    if (scheduler == 0) {
        return;
    }

    /*
     * 1. Limpiar colas que NO son dueñas de memoria.
     * Estas colas tienen referencias a barcos que también están en all_ships.
     */
    ship_queue_clear(&scheduler->waiting_arrival_queue);
    ship_queue_clear(&scheduler->ready_left_queue);
    ship_queue_clear(&scheduler->ready_right_queue);

    /*
     * 2. Limpiar canal.
     * Usamos canal_remove_ship() para mantener consistencia:
     * - positions[pos].occupied_by = 0
     * - active_ships[i] = 0
     * - active_count--
     * - active_direction = NONE si queda vacío
     */
    if (scheduler->canal.active_ships != 0) {
        for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
            ship_t* ship = scheduler->canal.active_ships[i];

            if (ship == 0) {
                continue;
            }

            canal_remove_ship(&scheduler->canal, ship);

            /*
             * canal_remove_ship() modifica active_ships.
             * Reiniciamos para no saltarnos slots.
             */
            i = -1;
        }
    }

    /*
     * 3. Defensa extra: dejar positions[] totalmente limpio.
     */
    if (scheduler->canal.positions != 0) {
        for (int i = 0; i < scheduler->canal.position_count; i++) {
            scheduler->canal.positions[i].occupied_by = 0;
        }
    }

    if (scheduler->canal.active_ships != 0) {
        for (int i = 0; i < scheduler->canal.max_active_ships; i++) {
            scheduler->canal.active_ships[i] = 0;
        }
    }

    scheduler->canal.active_count = 0;
    scheduler->canal.active_direction = SHIP_DIRECTION_NONE;

    /*
     * 4. Liberar todos los barcos desde all_ships.
     */
    while (!ship_queue_is_empty(&scheduler->all_ships)) {
        ship_t* ship =
            ship_queue_pop_front(&scheduler->all_ships);

        if (ship != 0) {
            free(ship);
        }
    }

    /*
     * 5. Reset lógico para snapshots.
     */
    scheduler->total_ships = 0;
    scheduler->completed_ships = 0;
    scheduler->intrusion_active = 0;
    scheduler->intrusion_abort_count = 0;

    /*
     * No reiniciamos current_tick ni next_ship_id necesariamente.
     * En shutdown ya no se crearán más barcos.
     */

    os_log_info("SCHEDULER: shutdown clear completed");
}