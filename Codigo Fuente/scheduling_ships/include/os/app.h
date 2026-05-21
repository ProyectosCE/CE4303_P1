#ifndef OS_APP_H
#define OS_APP_H

#include "io/io_snapshot.h"

int app_init(void);

int app_init_from_config_file(
    const char* config_path
);

void app_loop(void);

int app_is_done(void);

void app_destroy(void);

int app_run_from_config_file(
    const char* config_path,
    int max_ticks
);

int app_copy_io_snapshot(
    io_snapshot_t* out_snapshot
);

void app_on_ultrasonic_intrusion_changed(int active);

void app_on_ultrasonic_intrusion_changed(int active);

int app_get_intrusion_active(void);

#endif