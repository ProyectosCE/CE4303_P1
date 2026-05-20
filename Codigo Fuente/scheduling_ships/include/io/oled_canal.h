#ifndef IO_OLED_CANAL_H
#define IO_OLED_CANAL_H

#include "io/io_snapshot.h"

void oled_canal_init(void);

void oled_canal_update(
    const canal_oled_snapshot_t* snapshot
);

#endif