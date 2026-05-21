/**
 * @file ship_scheduler.h
 * @brief Declaraciones y estructuras para el planificador de barcos.
 */

#ifndef OS_SHIP_SCHEDULER_H
#define OS_SHIP_SCHEDULER_H

#include "os/canal.h"
#include "os/flow_control.h"
#include "os/ship_queue.h"
#include "os/ship_task.h"
#include "os/scheduler/scheduler_ops.h"
#include "ul_thread_scheduler.h"

/**
 * @brief Representa el planificador de barcos.
 */
typedef struct ship_scheduler {
    int current_tick; /**< Tick actual del planificador. */
    int next_ship_id; /**< ID del próximo barco a generar. */

    scheduler_kind_t kind; /**< Tipo de planificador. */
    int preemptive; /**< Indica si el planificador es preemptivo. */
    int rr_quantum_ticks; /**< Quantum de tiempo para Round Robin, en ticks. */

    ul_thread_scheduler_t policy_engine; /**< Motor de políticas para el planificador. */

    ship_queue_t all_ships; /**< Cola con todos los barcos. */
    ship_queue_t waiting_arrival_queue; /**< Cola de barcos esperando para llegar. */
    ship_queue_t ready_left_queue; /**< Cola de barcos listos para ir de izquierda a derecha. */
    ship_queue_t ready_right_queue; /**< Cola de barcos listos para ir de derecha a izquierda. */

    canal_t canal; /**< Canal asociado al planificador. */
    flow_control_t flow_control; /**< Control de flujo asociado al planificador. */

    const scheduler_ops_t* ops; /**< Operaciones específicas del planificador. */

    int total_ships; /**< Número total de barcos gestionados. */
    int completed_ships; /**< Número de barcos que han completado su recorrido. */

    int intrusion_active; /**< Indica si hay intrusión activa. */
    int intrusion_abort_count; /**< Número de abortos debido a intrusión. */

} ship_scheduler_t;

/**
 * @brief Inicializa el planificador de barcos con las configuraciones especificadas.
 *
 * @param scheduler Puntero al planificador a inicializar.
 * @param kind Tipo de planificador.
 * @param ops Operaciones específicas del planificador.
 * @param rr_quantum_ticks Quantum de tiempo para Round Robin, en ticks.
 * @param canal_position_count Número de posiciones en el canal.
 * @param canal_max_active_ships Máximo número de barcos activos en el canal.
 * @param flow_policy Política de control de flujo.
 * @param equidad_w Parámetro de equidad.
 * @param letrero_time_ticks Tiempo de letrero en ticks.
 * @param initial_flow_direction Dirección inicial del flujo.
 * @return int 0 si la inicialización fue exitosa, un valor negativo en caso de error.
 */
int ship_scheduler_init(
    ship_scheduler_t* scheduler,
    scheduler_kind_t kind,
    const scheduler_ops_t* ops,
    int rr_quantum_ticks,
    int canal_position_count,
    int canal_max_active_ships,
    flow_policy_t flow_policy,
    int equidad_w,
    int letrero_time_ticks,
    ship_direction_t initial_flow_direction
);

/**
 * @brief Libera los recursos asociados al planificador de barcos.
 *
 * @param scheduler Puntero al planificador a destruir.
 */
void ship_scheduler_destroy(ship_scheduler_t* scheduler);

/**
 * @brief Agrega un barco al planificador a partir de sus especificaciones.
 *
 * @param scheduler Puntero al planificador.
 * @param spec Puntero a las especificaciones del barco.
 * @return int 0 si el barco fue agregado exitosamente, un valor negativo en caso de error.
 */
int ship_scheduler_add_ship_from_spec(
    ship_scheduler_t* scheduler,
    const ship_spec_t* spec
);

/**
 * @brief Ejecuta un tick del planificador.
 *
 * @param scheduler Puntero al planificador.
 * @return int 0 si el tick fue procesado exitosamente, un valor negativo en caso de error.
 */
int ship_scheduler_tick(ship_scheduler_t* scheduler);

/**
 * @brief Ejecuta el planificador durante un número máximo de ticks.
 *
 * @param scheduler Puntero al planificador.
 * @param max_ticks Número máximo de ticks a ejecutar.
 * @return int 0 si la ejecución fue exitosa, un valor negativo en caso de error.
 */
int ship_scheduler_run(ship_scheduler_t* scheduler, int max_ticks);

/**
 * @brief Verifica si el planificador ha terminado su ejecución.
 *
 * @param scheduler Puntero al planificador.
 * @return int 1 si el planificador ha terminado, 0 en caso contrario.
 */
int ship_scheduler_is_done(const ship_scheduler_t* scheduler);

/**
 * @brief Obtiene la cola de barcos listos para una dirección específica.
 *
 * @param scheduler Puntero al planificador.
 * @param direction Dirección para la que se desea obtener la cola.
 * @return ship_queue_t* Puntero a la cola de barcos listos para la dirección especificada.
 */
ship_queue_t* ship_scheduler_get_ready_queue_for_direction(
    ship_scheduler_t* scheduler,
    ship_direction_t direction
);

/**
 * @brief Genera un nuevo ID único para un barco.
 *
 * @param scheduler Puntero al planificador.
 * @return int Nuevo ID generado.
 */
int ship_scheduler_generate_ship_id(ship_scheduler_t* scheduler);

/**
 * @brief Establece el estado de intrusión activa en el planificador.
 *
 * @param scheduler Puntero al planificador.
 * @param active 1 para activar la intrusión, 0 para desactivarla.
 */
void ship_scheduler_set_intrusion_active(
    ship_scheduler_t* scheduler,
    int active
);

/**
 * @brief Limpia el planificador para un apagado seguro.
 *
 * @param scheduler Puntero al planificador.
 */
void ship_scheduler_clear_for_shutdown(
    ship_scheduler_t* scheduler
);

#endif