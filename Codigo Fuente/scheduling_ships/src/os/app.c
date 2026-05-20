#include "os/app.h"

#include "os/app_config.h"
#include "os/app_config_loader.h"
#include "os/os_log.h"
#include "os/scheduler/ship_scheduler_factory.h"

#ifndef APP_DEFAULT_CONFIG_PATH
#define APP_DEFAULT_CONFIG_PATH "data/app_config.json"
#endif

static app_config_t g_app_config;
static ship_scheduler_t g_app_scheduler;
static int g_app_initialized = 0;
static int g_app_config_loaded = 0;

int app_init(void) {
    return app_init_from_config_file(APP_DEFAULT_CONFIG_PATH);
}

int app_init_from_config_file(
    const char* config_path
) {
    if (config_path == 0) {
        config_path = APP_DEFAULT_CONFIG_PATH;
    }

    if (g_app_initialized) {
        return 1;
    }

    if (!app_config_loader_load_from_file(config_path, &g_app_config)) {
        os_log_error("APP: could not load config file: %s", config_path);
        return 0;
    }

    g_app_config_loaded = 1;

    if (
        !ship_scheduler_factory_init_from_config(
            &g_app_scheduler,
            &g_app_config
        )
    ) {
        os_log_error("APP: could not initialize scheduler");
        app_config_destroy(&g_app_config);
        g_app_config_loaded = 0;
        return 0;
    }

    g_app_initialized = 1;

    os_log_info("APP: initialized from config: %s", config_path);

    return 1;
}

void app_loop(void) {
    if (!g_app_initialized) {
        return;
    }

    if (ship_scheduler_is_done(&g_app_scheduler)) {
        return;
    }

    ship_scheduler_tick(&g_app_scheduler);
}

int app_is_done(void) {
    if (!g_app_initialized) {
        return 1;
    }

    return ship_scheduler_is_done(&g_app_scheduler);
}

void app_destroy(void) {
    if (g_app_initialized) {
        ship_scheduler_destroy(&g_app_scheduler);
        g_app_initialized = 0;
    }

    if (g_app_config_loaded) {
        app_config_destroy(&g_app_config);
        g_app_config_loaded = 0;
    }
}

int app_run_from_config_file(
    const char* config_path,
    int max_ticks
) {
    if (!app_init_from_config_file(config_path)) {
        return 0;
    }

    int loops = 0;

    while (!app_is_done()) {
        if (max_ticks > 0 && loops >= max_ticks) {
            os_log_warn("APP: max ticks reached: %d", max_ticks);
            app_destroy();
            return 0;
        }

        app_loop();
        loops++;
    }

    app_destroy();

    return 1;
}