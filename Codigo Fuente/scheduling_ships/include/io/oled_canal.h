#ifndef OLED_CANAL_H
#define OLED_CANAL_H

#include "os/canal.h"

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

// Umbrales de prioridad para mapear a 3 simbolos (bajo/medio/alto).
#ifndef OLED_PRIO_LOW_MAX
#define OLED_PRIO_LOW_MAX 1
#endif

#ifndef OLED_PRIO_MED_MAX
#define OLED_PRIO_MED_MAX 2
#endif

/**
 * @brief Inicializa el modulo OLED.
 * @param canal_length Largo del canal (para mapear posiciones).
 */
void oled_canal_init(int canal_length);

/**
 * @brief Actualiza el frame OLED segun el estado del canal.
 * @param canal Canal actual (puede ser NULL).
 */
void oled_canal_update(const canal_t* canal);

/**
 * @brief Actualiza el frame OLED usando un snapshot (sin requerir locks externos).
 * @param canal_length Largo del canal.
 * @param pcb_snapshot Snapshot del PCB actual (o NULL si no hay RUNNING).
 */
void oled_canal_update_snapshot(int canal_length, const ship_thread_t* pcb_snapshot);

/**
 * @brief Limpia la pantalla OLED.
 */
void oled_canal_clear(void);

#endif