/**
 * @file io_snapshot.h
 * @brief Estructuras de instantáneas usadas por los subsistemas de E/S.
 */

#ifndef IO_SNAPSHOT_H
#define IO_SNAPSHOT_H

#include "os/ship.h"

#ifndef LEDS_COLA_MAX_POS
#define LEDS_COLA_MAX_POS 4
#endif

#ifndef OLED_CANAL_MAX_SHIPS
#define OLED_CANAL_MAX_SHIPS 14
#endif

/**
 * @brief Instantánea resumida para la interfaz de LEDs de cola.
 */
typedef struct {
    int ready_left_count;
    int ready_right_count;

    int left_priorities[LEDS_COLA_MAX_POS];
    int right_priorities[LEDS_COLA_MAX_POS];

    int active_count;
    int blocked_count;
    int completed_count;
    int total_ships;

    int intrusion_active;

    ship_direction_t active_direction;
} cola_leds_snapshot_t;

/**
 * @brief Representa un barco individual en la instantánea del canal OLED.
 */
typedef struct {
    int id;
    ship_direction_t direction;
    int priority;
    int speed;
    int canal_pos;
} oled_ship_snapshot_t;

/**
 * @brief Lista compacta de barcos visibles en la pantalla OLED del canal.
 */
typedef struct {
    int count;
    oled_ship_snapshot_t ships[OLED_CANAL_MAX_SHIPS];
} oled_canal_snapshot_list_t;

/**
 * @brief Instantánea de alto nivel para el panel OLED del canal.
 */
typedef struct {
    int current_tick;

    const char* scheduler_name;
    const char* flow_policy_name;

    ship_direction_t active_direction;

    int active_count;
    int max_active_ships;

    int position_count;

    int ready_left_count;
    int ready_right_count;

    int completed_count;
    int total_ships;

    int intrusion_active;

    oled_canal_snapshot_list_t active_ships;
} canal_oled_snapshot_t;

/**
 * @brief Instantánea agregada de todos los subsistemas de E/S.
 */
typedef struct {
    cola_leds_snapshot_t cola_leds;
    canal_oled_snapshot_t canal_oled;

    int intrusion_active;
} io_snapshot_t;

#endif