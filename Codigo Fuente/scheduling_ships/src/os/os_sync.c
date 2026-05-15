/**
 * @file os_sync.c
 * @brief Primitivas de sincronización del OS (wrapper sobre ULT).
 *
 * @details
 * Este módulo centraliza el mecanismo de exclusión mutua utilizado por la
 * lógica del OS (scheduler/canal/app) para proteger estructuras compartidas.
 *
 * Implementación:
 * - En este proyecto se delega a `ul_thread_sync_*()` del runtime ULT.
 *
 * Nota:
 * - La granularidad es de “candado global” (lock único). Se usa para proteger
 *   invariantes del modelo lógico en operaciones compuestas.
 */

#include "os/os_sync.h"


// Nuevas importaciones ULT
#include <ul_thread_sync.h>

/**
 * @brief Inicializa el subsistema de sincronización del OS.
 *
 * @details Llamar una vez durante `app_init()` antes de usar lock/unlock.
 */
void os_sync_init(void) {
    ul_thread_sync_init();
}

/**
 * @brief Entra a la sección crítica global del OS.
 */
void os_sync_lock(void) {
    ul_thread_sync_lock();
}

/**
 * @brief Sale de la sección crítica global del OS.
 */
void os_sync_unlock(void) {
    ul_thread_sync_unlock();
}