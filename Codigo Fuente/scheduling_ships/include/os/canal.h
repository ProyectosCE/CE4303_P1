typedef struct {
/**
 * @file canal.h
 * @brief Definición y operaciones sobre el canal de navegación de barcos.
 *
 * Este módulo modela el canal físico por donde transitan los barcos, su estado,
 * las políticas de flujo y las operaciones para aceptar, mover y gestionar barcos.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef OS_CANAL_H
#define OS_CANAL_H

#include "os/ship_thread.h"
#include "os/flow_control.h"

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @def CANAL_MAX_CELLS
 * @brief Número máximo de celdas físicas del canal.
 */
#ifndef CANAL_MAX_CELLS
#define CANAL_MAX_CELLS 128
#endif

/**
 * @def CANAL_MAX_ACTIVE
 * @brief Número máximo de barcos activos simultáneamente en el canal.
 */
#ifndef CANAL_MAX_ACTIVE
#define CANAL_MAX_ACTIVE 14
#endif

/**
 * @struct canal_t
 * @brief Estructura que representa el estado físico y lógico del canal.
 *
 * Incluye información sobre barcos activos, política de flujo, celdas físicas y compatibilidad legacy.
 */
typedef struct {
    int length; /**< Largo del canal en celdas. */

    /** Estado físico del canal. */
    int active_count; /**< Cantidad de barcos actualmente en el canal. */
    int active_direction; /**< Sentido actual del canal (DIR_LEFT_TO_RIGHT, DIR_RIGHT_TO_LEFT, FLOW_DIR_NONE). */
    ship_thread_t* active[CANAL_MAX_ACTIVE]; /**< Barcos activos en el canal. */

    /**
     * Compatibilidad temporal con el diseño anterior.
     * Ya NO debe usarse para decidir si puede entrar otro barco.
     * Solo queda para código viejo que todavía consulta canal.running.
     */
    int has_running; /**< Indica si hay un barco "corriendo" (legacy). */
    ship_thread_t* running; /**< Puntero al barco "corriendo" (legacy). */

    /** Política de flujo del canal. */
    flow_control_t flow;

    /**
     * Celdas físicas del canal.
     * -1 significa vacío, otro valor es el id del barco.
     */
    int cells[CANAL_MAX_CELLS];

#if defined(ARDUINO)
    SemaphoreHandle_t cell_mutex[CANAL_MAX_CELLS]; /**< Mutex por celda para concurrencia en Arduino. */
#endif
} canal_t;

/**
 * @brief Inicializa el canal con largo y política de flujo.
 * @param canal Puntero al canal a inicializar.
 * @param length Largo del canal en celdas.
 * @param flow_policy Política de flujo a aplicar.
 */
void canal_init(
    canal_t* canal,
    int length,
    flow_policy_t flow_policy
);

/**
 * @brief Indica si el canal puede aceptar un barco dado su estado actual.
 * @param canal Puntero al canal.
 * @param ship_thread Puntero al barco a evaluar.
 * @return 1 si puede aceptar, 0 si no.
 */
int canal_can_accept(
    canal_t* canal,
    ship_thread_t* ship_thread
);

/**
 * @brief Intenta ingresar un barco al canal.
 * @param canal Puntero al canal.
 * @param ship_thread Puntero al barco.
 * @return 1 si ingresó, 0 si no.
 */
int canal_try_enter(
    canal_t* canal,
    ship_thread_t* ship_thread
);

/**
 * @brief Avanza un barco una posición en el canal.
 * @param canal Puntero al canal.
 * @param ship_thread Puntero al barco.
 * @return 1 si avanzó, 0 si no.
 */
int canal_step_ship(
    canal_t* canal,
    ship_thread_t* ship_thread
);

/**
 * @brief Avanza un barco una posición (alias de canal_step_ship).
 */
int canal_avanzar_una_pos(
    canal_t* canal,
    ship_thread_t* ship_thread
);

/**
 * @brief Indica si un barco puede avanzar en el canal.
 * @param canal Puntero al canal.
 * @param ship_thread Puntero al barco.
 * @return 1 si puede avanzar, 0 si no.
 */
int canal_can_advance(
    canal_t* canal,
    const ship_thread_t* ship_thread
);

/**
 * @brief Devuelve el id del barco que bloquea el avance de otro.
 * @param canal Puntero al canal.
 * @param ship_thread Puntero al barco bloqueado.
 * @return id del barco bloqueador, o -1 si no hay bloqueo.
 */
int canal_blocker_id(
    canal_t* canal,
    const ship_thread_t* ship_thread
);

/**
 * @brief Devuelve la cantidad de barcos activos en el canal.
 * @param canal Puntero al canal.
 * @return Número de barcos activos.
 */
int canal_active_count(
    const canal_t* canal
);

/**
 * @brief Obtiene el sentido actual del canal.
 * @param canal Puntero al canal.
 * @return DIR_LEFT_TO_RIGHT, DIR_RIGHT_TO_LEFT, o FLOW_DIR_NONE si está vacío o canal es NULL.
 */
int canal_get_active_direction(
    const canal_t* canal
);

/**
 * @brief Devuelve el puntero al barco activo en la posición dada.
 * @param canal Puntero al canal.
 * @param index Índice del barco activo.
 * @return Puntero al barco, o NULL si fuera de rango.
 */
ship_thread_t* canal_active_at(
    const canal_t* canal,
    int index
);

/**
 * @brief Ordena los barcos activos de frente a fondo en el canal.
 * @param canal Puntero al canal.
 */
void canal_sort_active_front_to_back(
    canal_t* canal
);

/**
 * @brief Recoge los barcos que han terminado su recorrido en el canal.
 * @param canal Puntero al canal.
 * @param finished Arreglo de punteros a llenar con barcos terminados.
 * @param max_finished Máximo número de barcos a recoger.
 * @return Cantidad de barcos recogidos.
 */
int canal_collect_finished(
    canal_t* canal,
    ship_thread_t** finished,
    int max_finished
);

/**
 * @brief Indica si el canal está completamente libre de barcos.
 * @param canal Puntero al canal.
 * @return 1 si está libre, 0 si no.
 */
int canal_is_free(
    canal_t* canal
);

/**
 * @brief Bloquea todas las celdas del canal (uso en concurrencia).
 * @param canal Puntero al canal.
 */
void canal_lock_all_cells(
    canal_t* canal
);

/**
 * @brief Desbloquea todas las celdas del canal (uso en concurrencia).
 * @param canal Puntero al canal.
 */
void canal_unlock_all_cells(
    canal_t* canal
);

/**
 * @brief Variante de ingreso de barco al canal con timestamp.
 * @param canal Puntero al canal.
 * @param ship_thread Puntero al barco.
 * @param now_ticks Timestamp actual.
 * @return 1 si ingresó, 0 si no.
 */
int canal_try_enter_new(
    canal_t* canal,
    ship_thread_t* ship_thread,
    int now_ticks
);

/**
 * @brief Restaura un barco suspendido al canal.
 * @param canal Puntero al canal.
 * @param pcb Puntero al PCB del barco.
 * @param now_ticks Timestamp actual.
 * @return 1 si restauró, 0 si no.
 */
int canal_try_restore_ship(
    canal_t* canal,
    ship_thread_t* pcb,
    int now_ticks
);

/**
 * @brief Suspende un barco en el canal por una razón dada.
 * @param canal Puntero al canal.
 * @param ship_thread Puntero al barco.
 * @param now_ticks Timestamp actual.
 * @param reason Cadena con la razón de suspensión.
 * @return 1 si suspendió, 0 si no.
 */
int canal_suspend_ship(
    canal_t* canal,
    ship_thread_t* ship_thread,
    int now_ticks,
    const char* reason
);

/*
 * Funciones legacy.
 * Se pueden mantener temporalmente mientras se refactoriza app.c
 * y ship_dispatcher.c, pero ya no deben controlar el flujo principal.
 */

/**
 * @brief Elimina el barco "actual" del canal (legacy).
 * @param canal Puntero al canal.
 * @return Puntero al barco eliminado.
 */
ship_thread_t* canal_remove_current(
    canal_t* canal
);

/**
 * @brief Actualiza el estado del canal (legacy).
 * @param canal Puntero al canal.
 * @return Puntero al barco actualizado.
 */
ship_thread_t* canal_update(
    canal_t* canal
);

#ifdef __cplusplus
}
#endif

#endif