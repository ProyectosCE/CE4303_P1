#include "os/scheduler/ship_scheduler_factory.h"

#include "os/os_log.h"
#include "os/scheduler/nonpreemptive/scheduler_fcfs.h"
#include "os/scheduler/nonpreemptive/scheduler_priority.h"
#include "os/scheduler/nonpreemptive/scheduler_sjf.h"
#include "os/scheduler/preemptive/scheduler_rr.h"
#include "os/scheduler/preemptive/scheduler_srtn.h"
#include "os/scheduler/preemptive/scheduler_edf.h"

#ifndef EDF_UTIL_SCALE
#define EDF_UTIL_SCALE 1000000L
#endif

static int edf_ceil_div(
    int numerator,
    int denominator
) {
    if (denominator <= 0) {
        return 0x7fffffff;
    }

    if (numerator <= 0) {
        return 0;
    }

    return (numerator + denominator - 1) / denominator;
}

static int ship_scheduler_factory_validate_edf_feasibility(
    const app_config_t* config
) {
    if (config == 0) {
        return 0;
    }

    if (config->scheduler.type != SCHEDULER_EDF) {
        return 1;
    }

    int deadline = config->canal.max_crossing_time_ticks;

    if (deadline <= 0) {
        os_log_error(
            "EDF: canal.max_crossing_time_ticks must be > 0"
        );
        return 0;
    }

    long utilization_scaled = 0;

    for (int i = 0; i < config->ship_count; i++) {
        const ship_spec_t* ship = &config->ships[i];

        if (ship->period_ticks <= 0) {
            os_log_error(
                "EDF: ship index=%d has invalid period_ticks=%d",
                i,
                ship->period_ticks
            );
            return 0;
        }

        if (ship->period_ticks < deadline) {
            os_log_error(
                "EDF: ship index=%d period_ticks=%d is less than deadline=%d",
                i,
                ship->period_ticks,
                deadline
            );
            return 0;
        }

        int c_i = edf_ceil_div(
            ship->wcet_ticks,
            ship->speed
        );

        if (c_i > deadline) {
            os_log_error(
                "EDF: ship index=%d cannot meet deadline C=%d D=%d speed=%d",
                i,
                c_i,
                deadline,
                ship->speed
            );
            return 0;
        }

        /*
         * Utilización conservadora:
         *   ceil((C_i / T_i) * EDF_UTIL_SCALE)
         */
        long contribution =
            (((long)c_i * EDF_UTIL_SCALE) + ship->period_ticks - 1) /
            ship->period_ticks;

        utilization_scaled += contribution;

        os_log_info(
            "EDF_CHECK: ship_index=%d C=%d D=%d T=%d contribution=%ld/%ld",
            i,
            c_i,
            deadline,
            ship->period_ticks,
            contribution,
            EDF_UTIL_SCALE
        );

        if (utilization_scaled > EDF_UTIL_SCALE) {
            os_log_error(
                "EDF: utilization exceeded U=%ld/%ld",
                utilization_scaled,
                EDF_UTIL_SCALE
            );
            return 0;
        }
    }

    os_log_info(
        "EDF: feasible utilization U=%ld/%ld",
        utilization_scaled,
        EDF_UTIL_SCALE
    );

    return 1;
}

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
            return scheduler_edf_get_ops();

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

    if (!ship_scheduler_factory_validate_edf_feasibility(config)) {
        return 0;
    }

    const scheduler_ops_t* ops =
        ship_scheduler_factory_get_ops(config->scheduler.type);

    if (ops == 0) {
        os_log_error(
            "Scheduler not implemented: %s",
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