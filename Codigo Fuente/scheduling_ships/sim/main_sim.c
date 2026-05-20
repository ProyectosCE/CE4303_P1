#include "sim/main_sim.h"

#include "os/app.h"
#include "os/os_log.h"

#include "io/io_task.h"

#include <stdio.h>
#include <stdlib.h>

static int parse_positive_int(
    const char* text,
    int fallback
) {
    if (text == 0) {
        return fallback;
    }

    int value = atoi(text);

    if (value <= 0) {
        return fallback;
    }

    return value;
}

int pc_sim_run(
    const char* config_path,
    int max_ticks
) {
    if (config_path == 0) {
        config_path = PC_SIM_DEFAULT_CONFIG_PATH;
    }

    if (max_ticks <= 0) {
        max_ticks = PC_SIM_MAX_TICKS;
    }

    os_log_info(
        "PC_SIM: starting simulation config=%s max_ticks=%d",
        config_path,
        max_ticks
    );

    if (!app_init_from_config_file(config_path)) {
        os_log_error("PC_SIM: could not initialize app");
        app_destroy();
        return 1;
    }

    if (!io_task_start(500)) {
    os_log_warn("PC_SIM: IO task could not start");
    }


    int loops = 0;

    while (!app_is_done() && loops < max_ticks) {
        app_loop();
        loops++;
    }

    io_task_stop();

    if (app_is_done()) {
        os_log_info(
            "PC_SIM: simulation finished successfully ticks=%d",
            loops
        );

        app_destroy();
        return 0;
    }

    os_log_warn(
        "PC_SIM: simulation aborted by tick limit ticks=%d max_ticks=%d",
        loops,
        max_ticks
    );

    app_destroy();
    return 1;
}

int main(
    int argc,
    char** argv
) {
    const char* config_path = PC_SIM_DEFAULT_CONFIG_PATH;
    int max_ticks = PC_SIM_MAX_TICKS;

    if (argc >= 2) {
        config_path = argv[1];
    }

    if (argc >= 3) {
        max_ticks = parse_positive_int(argv[2], PC_SIM_MAX_TICKS);
    }

    return pc_sim_run(config_path, max_ticks);
}