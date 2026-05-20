#ifndef OS_APP_H
#define OS_APP_H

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

#endif