/**
 * @file scheduler_types.h
 * @brief Tipos, conversiones y utilidades comunes para la clasificación de planificadores.
 */

#ifndef OS_SCHEDULER_TYPES_H
#define OS_SCHEDULER_TYPES_H

#include "ul_thread_scheduler.h"

#include <string.h>

/**
 * @brief Identificadores lógicos de los algoritmos de planificación soportados.
 */
typedef enum {
    SCHEDULER_FCFS = 0,
    SCHEDULER_RR,
    SCHEDULER_PRIORITY,
    SCHEDULER_SJF,
    SCHEDULER_SRTN,
    SCHEDULER_EDF,
    SCHEDULER_UNKNOWN
} scheduler_kind_t;

/**
 * @brief Clasifica un algoritmo como expulsivo o no expulsivo.
 */
typedef enum {
    SCHEDULER_NONPREEMPTIVE = 0,
    SCHEDULER_PREEMPTIVE
} scheduler_preemption_type_t;

/**
 * @brief Convierte un identificador de planificador a su representación textual.
 *
 * @param kind Tipo de planificador a convertir.
 * @return const char* Nombre legible del tipo de planificador.
 */
static inline const char* scheduler_kind_to_string(
    scheduler_kind_t kind
) {
    switch (kind) {
        case SCHEDULER_FCFS:
            return "FCFS";

        case SCHEDULER_RR:
            return "RR";

        case SCHEDULER_PRIORITY:
            return "PRIORITY";

        case SCHEDULER_SJF:
            return "SJF";

        case SCHEDULER_SRTN:
            return "SRTN";

        case SCHEDULER_EDF:
            return "EDF";

        case SCHEDULER_UNKNOWN:
        default:
            return "UNKNOWN";
    }
}

/**
 * @brief Convierte una cadena de texto al identificador de planificador correspondiente.
 *
 * Acepta alias históricos como "FIFO" para FCFS y "Priority" para PRIORITY.
 *
 * @param value Cadena de entrada.
 * @return scheduler_kind_t Tipo de planificador detectado o SCHEDULER_UNKNOWN si no coincide.
 */
static inline scheduler_kind_t scheduler_kind_from_string(
    const char* value
) {
    if (value == 0) {
        return SCHEDULER_UNKNOWN;
    }

    if (strcmp(value, "FCFS") == 0) {
        return SCHEDULER_FCFS;
    }

    if (strcmp(value, "FIFO") == 0) {
        return SCHEDULER_FCFS;
    }

    if (strcmp(value, "RR") == 0) {
        return SCHEDULER_RR;
    }

    if (strcmp(value, "PRIORITY") == 0) {
        return SCHEDULER_PRIORITY;
    }

    if (strcmp(value, "Priority") == 0) {
        return SCHEDULER_PRIORITY;
    }

    if (strcmp(value, "SJF") == 0) {
        return SCHEDULER_SJF;
    }

    if (strcmp(value, "SRTN") == 0) {
        return SCHEDULER_SRTN;
    }

    if (strcmp(value, "EDF") == 0) {
        return SCHEDULER_EDF;
    }

    return SCHEDULER_UNKNOWN;
}

/**
 * @brief Indica si un tipo de planificador es expulsivo.
 *
 * @param kind Tipo de planificador a evaluar.
 * @return int 1 si el algoritmo es expulsivo, 0 en caso contrario.
 */
static inline int scheduler_kind_is_preemptive(
    scheduler_kind_t kind
) {
    switch (kind) {
        case SCHEDULER_RR:
        case SCHEDULER_SRTN:
        case SCHEDULER_EDF:
            return 1;

        case SCHEDULER_FCFS:
        case SCHEDULER_PRIORITY:
        case SCHEDULER_SJF:
        case SCHEDULER_UNKNOWN:
        default:
            return 0;
    }
}

/**
 * @brief Obtiene la clasificación de expulsividad del planificador.
 *
 * @param kind Tipo de planificador a evaluar.
 * @return scheduler_preemption_type_t Tipo de expulsividad asociado.
 */
static inline scheduler_preemption_type_t scheduler_kind_preemption_type(
    scheduler_kind_t kind
) {
    return scheduler_kind_is_preemptive(kind)
        ? SCHEDULER_PREEMPTIVE
        : SCHEDULER_NONPREEMPTIVE;
}

/**
 * @brief Mapea el tipo de planificador interno a la política de ejecución de ul_thread.
 *
 * @param kind Tipo de planificador a convertir.
 * @return ul_sched_policy_t Política equivalente de la capa ul_thread.
 */
static inline ul_sched_policy_t scheduler_kind_to_ul_policy(
    scheduler_kind_t kind
) {
    switch (kind) {
        case SCHEDULER_FCFS:
            return UL_SCHED_FIFO;

        case SCHEDULER_RR:
            return UL_SCHED_RR;

        case SCHEDULER_PRIORITY:
            return UL_SCHED_PRIORITY;

        case SCHEDULER_SJF:
            return UL_SCHED_SJF;

        case SCHEDULER_SRTN:
            return UL_SCHED_SRTN;

        case SCHEDULER_EDF:
            return UL_SCHED_EDF;

        case SCHEDULER_UNKNOWN:
        default:
            return UL_SCHED_FIFO;
    }
}

#endif