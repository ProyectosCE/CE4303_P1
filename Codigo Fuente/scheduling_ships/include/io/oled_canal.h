#ifndef IO_OLED_CANAL_H
#define IO_OLED_CANAL_H

#include "io/io_snapshot.h"

#ifdef __cplusplus
extern "C" {
#endif

void oled_canal_init(void);

void oled_canal_update(
    const canal_oled_snapshot_t* snapshot
);

int oled_canal_get_last_snapshot_list(
    int* canal_len_out,
    oled_canal_snapshot_list_t* list_out
);

#ifdef __cplusplus
}
#endif

#endif