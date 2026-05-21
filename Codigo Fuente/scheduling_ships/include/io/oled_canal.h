/**
 * @file oled_canal.h
 * @brief Interfaz de actualización del panel OLED del canal.
 */

#ifndef IO_OLED_CANAL_H
#define IO_OLED_CANAL_H

#include "io/io_snapshot.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Inicializa el subsistema OLED del canal.
 */
void oled_canal_init(void);

/**
 * @brief Actualiza la representación OLED del canal con una nueva instantánea.
 *
 * @param snapshot Puntero a la instantánea del canal que se desea mostrar.
 */
void oled_canal_update(
    const canal_oled_snapshot_t* snapshot
);

/**
 * @brief Obtiene la última lista de barcos mostrada en el OLED del canal.
 *
 * @param canal_len_out Puntero donde se almacenará la cantidad de barcos observados.
 * @param list_out Puntero donde se copiará la lista de barcos mostrada.
 * @return int 0 si la operación fue exitosa, un valor negativo en caso de error.
 */
int oled_canal_get_last_snapshot_list(
    int* canal_len_out,
    oled_canal_snapshot_list_t* list_out
);

#ifdef __cplusplus
}
#endif

#endif