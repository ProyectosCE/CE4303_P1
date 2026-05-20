#include "os/app.h"

#include "os/app_config.h"
#include "os/app_config_loader.h"
#include "os/os_log.h"
#include "os/scheduler/ship_scheduler_factory.h"

#include <stdio.h>

int app_run_from_config_file(
    const char* config_path,
    int max_ticks
) {
    if (config_path == 0) {
        os_log_error("Config path is null");
        return 0;
    }

    app_config_t config;

    if (!app_config_loader_load_from_file(config_path, &config)) {
        os_log_error("Could not load app config");
        return 0;
    }

    ship_scheduler_t scheduler;

    if (!ship_scheduler_factory_init_from_config(&scheduler, &config)) {
        app_config_destroy(&config);
        os_log_error("Could not initialize scheduler");
        return 0;
    }

    os_log_info("Starting simulation");

    int ok = ship_scheduler_run(&scheduler, max_ticks);

    ship_scheduler_destroy(&scheduler);
    app_config_destroy(&config);

    return ok;
}

#if !defined(ARDUINO)

int main(int argc, char** argv) {
    const char* config_path = "config/simulation.json";
    int max_ticks = 1000;

    if (argc >= 2) {
        config_path = argv[1];
    }

    if (argc >= 3) {
        sscanf(argv[2], "%d", &max_ticks);
    }

    int ok = app_run_from_config_file(config_path, max_ticks);

    return ok ? 0 : 1;
}

#endif