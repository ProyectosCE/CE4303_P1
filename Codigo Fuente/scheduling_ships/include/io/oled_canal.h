#ifndef IO_OLED_CANAL_H
#define IO_OLED_CANAL_H

#include "io/io_snapshot.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef OLED_CANAL_MAX_SHIPS
#define OLED_CANAL_MAX_SHIPS 14
#endif

typedef struct {
    int id;
    int direction;
    int priority;
    int speed;
    int canal_pos;
} oled_ship_snapshot_t;

typedef struct {
    int count;
    oled_ship_snapshot_t ships[OLED_CANAL_MAX_SHIPS];
} oled_canal_snapshot_list_t;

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