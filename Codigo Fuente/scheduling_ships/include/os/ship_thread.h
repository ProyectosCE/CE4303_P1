

/**
 * @file ship_thread.h
 * @brief PCB y contexto de ejecución de barcos en el sistema operativo.
 *
 * Define el PCB extendido para cada barco, su estado de ejecución y funciones de inicialización.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef OS_SHIP_THREAD_H
#define OS_SHIP_THREAD_H

#include "os/ship.h"
#include <ul_thread.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @def SHIP_TASK_STACK_BYTES
 * @brief Tamaño de stack por defecto para la tarea de barco (en bytes).
 */
#ifndef SHIP_TASK_STACK_BYTES
#define SHIP_TASK_STACK_BYTES 4096
#endif

#if defined(ARDUINO)
/**
 * @def SHIP_TASK_STACK_WORDS
 * @brief Tamaño de stack en palabras para FreeRTOS.
 */
#define SHIP_TASK_STACK_WORDS \
    ((SHIP_TASK_STACK_BYTES + sizeof(StackType_t) - 1) / sizeof(StackType_t))
#endif

/**
 * @enum ship_exec_state_t
 * @brief Estados de ejecución de un barco en el sistema operativo.
 */
typedef enum {
    SHIP_EXEC_OUTSIDE = 0,      /**< Fuera del canal. */
    SHIP_EXEC_READY,            /**< Listo para ejecutar. */
    SHIP_EXEC_RUNNING,          /**< En ejecución. */
    SHIP_EXEC_BLOCKED_POS,      /**< Bloqueado por posición. */
    SHIP_EXEC_SUSPENDED,        /**< Suspendido. */
    SHIP_EXEC_WAIT_RESTORE,     /**< Esperando restauración. */
    SHIP_EXEC_DONE              /**< Finalizado. */
} ship_exec_state_t;

/**
 * @struct ship_thread_t
 * @brief PCB extendido y contexto de ejecución de un barco.
 *
 * Incluye el PCB, estado de ejecución, métricas y contexto de canal.
 */
typedef struct {
    ul_thread_t thread;             /**< Contexto de hilo de usuario. */
    ship_t ship;                    /**< PCB del barco. */
    int canal_pos;                  /**< Posición actual en el canal. */
    void* canal_ctx;                /**< Contexto adicional del canal. */
    int last_move_result;           /**< Resultado del último movimiento. */
    int blocked_by_id;              /**< ID del barco que bloquea (si aplica). */
#if defined(ARDUINO)
    TaskHandle_t task_handle;       /**< Handle de tarea FreeRTOS. */
    StaticTask_t task_tcb;          /**< TCB estático para FreeRTOS. */
    StackType_t task_stack[SHIP_TASK_STACK_WORDS]; /**< Stack estático. */
    int core_id;                    /**< Núcleo de ejecución. */
#endif
    ship_exec_state_t exec_state;   /**< Estado de ejecución del barco. */
    int saved_canal_pos;            /**< Posición guardada para restauración. */
    int has_saved_position;         /**< Indica si hay posición guardada. */
    int rr_quantum_remaining;       /**< Quantum restante para RR. */
    int estimated_total_ticks;      /**< Estimación total de ticks (SJF/SRTN/EDF). */
    int estimated_remaining_ticks;  /**< Estimación restante de ticks. */
    int execution_order;            /**< Orden de ejecución para desempate FCFS. */
} ship_thread_t;

/**
 * @brief Crea un PCB extendido para un barco.
 * @param ship Puntero al barco base.
 * @param arrival_time_ticks Tiempo de arribo en ticks.
 * @param deadline_ticks Deadline relativo en ticks.
 * @return PCB extendido inicializado.
 */
ship_thread_t ship_thread_create(
    const ship_t* ship,
    int arrival_time_ticks,
    int deadline_ticks
);

/**
 * @brief Inicializa un PCB extendido a partir de un barco base.
 * @param st Puntero al PCB extendido.
 * @param ship Puntero al barco base.
 * @param arrival_time_ticks Tiempo de arribo en ticks.
 * @param deadline_ticks Deadline relativo en ticks.
 */
void ship_thread_init_from_ship(
    ship_thread_t* st,
    const ship_t* ship,
    int arrival_time_ticks,
    int deadline_ticks
);

/**
 * @brief Función principal de la tarea de barco (para RTOS).
 * @param arg Argumento de la tarea (PCB extendido).
 */
void ship_task(void* arg);

#ifdef __cplusplus
}
#endif

#endif
#endif