#ifndef OS_APP_CONFIG_LOADER_H
#define OS_APP_CONFIG_LOADER_H

#include "os/app_config.h"

int app_config_loader_load_from_file(
    const char* path,
    app_config_t* config
);

#endif