#ifndef IO_SERIAL_COMM_H
#define IO_SERIAL_COMM_H

#include "io/io_snapshot.h"

#ifdef __cplusplus
extern "C" {
#endif

void io_serial_comm_init(void);

void io_serial_comm_update(
    const io_snapshot_t* snapshot
);

#ifdef __cplusplus
}
#endif

#endif