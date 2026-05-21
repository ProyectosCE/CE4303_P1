/**
 * @file io_serial_comm.h
 * @brief Interfaz de comunicación serial para publicar instantáneas de E/S.
 */

#ifndef IO_SERIAL_COMM_H
#define IO_SERIAL_COMM_H

#include "io/io_snapshot.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Inicializa el canal de comunicación serial de E/S.
 */
void io_serial_comm_init(void);

/**
 * @brief Publica una instantánea de E/S a través del mecanismo serial.
 *
 * @param snapshot Puntero a la instantánea que se desea transmitir.
 */
void io_serial_comm_update(
    const io_snapshot_t* snapshot
);

#ifdef __cplusplus
}
#endif

#endif