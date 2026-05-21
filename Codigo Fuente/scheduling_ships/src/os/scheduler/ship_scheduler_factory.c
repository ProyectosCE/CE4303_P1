#include "os/scheduler/ship_scheduler_factory.h"

#include "os/os_log.h"
#include "os/scheduler/nonpreemptive/scheduler_fcfs.h"
#include "os/scheduler/nonpreemptive/scheduler_priority.h"
#include "os/scheduler/preemptive/scheduler_rr.h"
#include "os/scheduler/nonpreemptive/scheduler_sjf.h"
#include "os/scheduler/preemptive/scheduler_srtn.h"

static const scheduler_ops_t* ship_scheduler_factory_get_ops(
    scheduler_kind_t kind
) {
    switch (kind) {
        case SCHEDULER_FCFS:
            return scheduler_fcfs_get_ops();

        case SCHEDULER_PRIORITY:
            return scheduler_priority_get_ops();

        case SCHEDULER_RR:
            return scheduler_rr_get_ops();

        case SCHEDULER_SJF:
            return scheduler_sjf_get_ops();

        case SCHEDULER_SRTN:
            return scheduler_srtn_get_ops();
        case SCHEDULER_EDF:
        case SCHEDULER_UNKNOWN:
        default:
            return 0;
    }
}

int ship_scheduler_factory_init_from_config(
    ship_scheduler_t* scheduler,
    const app_config_t* config
) {
    if (scheduler == 0 || config == 0) return 0;

    const scheduler_ops_t* ops =
        ship_scheduler_factory_get_ops(config->scheduler.type);

    if (ops == 0) {
        os_log_error(
            "Scheduler not implemented in stage 1: %s",
            scheduler_kind_to_string(config->scheduler.type)
        );
        return 0;
    }

    if (
        !ship_scheduler_init(
            scheduler,
            config->scheduler.type,
            ops,
            config->scheduler.rr_quantum_ticks,
            config->canal.position_count,
            config->canal.max_active_ships,
            config->flow_control.policy,
            config->flow_control.equidad_w,
            config->flow_control.letrero_time_ticks,
            config->flow_control.initial_direction
        )
    ) {
        return 0;
    }

    for (int i = 0; i < config->ship_count; i++) {
        if (
            !ship_scheduler_add_ship_from_spec(
                scheduler,
                &config->ships[i]
            )
        ) {
            os_log_error("Could not add ship from config index=%d", i);
            return 0;
        }
    }

    return 1;
}