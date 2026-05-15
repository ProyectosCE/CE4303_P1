#ifndef IO_OLED_CANAL_H
#define IO_OLED_CANAL_H

#include "os/canal.h"
#include "os/ship.h"
#include <ul_thread.h>

/**
 * @file oled_canal.h
 * @brief Visualizacion del canal en pantalla OLED.
 */

#ifndef OLED_CANAL_WIDTH
#define OLED_CANAL_WIDTH 128
#endif

#ifndef OLED_CANAL_HEIGHT
#define OLED_CANAL_HEIGHT 64
#endif

#ifndef OLED_PRIO_LOW_MAX
#define OLED_PRIO_LOW_MAX 1
#endif

#ifndef OLED_PRIO_MED_MAX
#define OLED_PRIO_MED_MAX 2
#endif

#ifndef OLED_CANAL_TASK_STACK_BYTES
#define OLED_CANAL_TASK_STACK_BYTES 8192
#endif

#ifndef OLED_CANAL_MAX_SHIPS
#define OLED_CANAL_MAX_SHIPS CANAL_MAX_ACTIVE
#endif

typedef struct {
    int core_id;
    int priority;
} oled_canal_task_config_t;

typedef struct {
    int id;
    int direction;
    int priority;
    int speed;

    int canal_pos;

    int total_time;
    int remaining_time;
    int quantum;

    ship_state_t ship_state;
    ul_thread_state_t thread_state;
} oled_ship_snapshot_t;

typedef struct {
    int count;
    oled_ship_snapshot_t ships[OLED_CANAL_MAX_SHIPS];
} oled_canal_snapshot_list_t;

void oled_canal_init(int canal_length);

void oled_canal_update(const canal_t* canal);

void oled_canal_update_snapshot(
    int canal_len,
    const oled_ship_snapshot_t* ship
);

void oled_canal_update_snapshot_list(
    int canal_len,
    const oled_canal_snapshot_list_t* list
);

void oled_canal_clear(void);

void oled_canal_start_task(
    const oled_canal_task_config_t* config
);

void oled_canal_publish_snapshot(
    int canal_len,
    const oled_ship_snapshot_t* ship
);

void oled_canal_publish_snapshot_list(
    int canal_len,
    const oled_canal_snapshot_list_t* list
);

#endif