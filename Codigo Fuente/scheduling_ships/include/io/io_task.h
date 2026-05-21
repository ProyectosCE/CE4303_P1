/**
 * @file io_task.h
 * @brief Control de la tarea periódica encargada de actualizar los subsistemas de E/S.
 */

#ifndef IO_TASK_H
#define IO_TASK_H

/**
 * @brief Inicia la tarea periódica de E/S.
 *
 * @param interval_ms Intervalo de ejecución en milisegundos.
 * @return int 0 si el inicio fue exitoso, un valor negativo en caso de error.
 */
int io_task_start(int interval_ms);

/**
 * @brief Detiene la tarea periódica de E/S.
 */
void io_task_stop(void);

/**
 * @brief Indica si la tarea periódica de E/S se encuentra en ejecución.
 *
 * @return int 1 si la tarea está ejecutándose, 0 en caso contrario.
 */
int io_task_is_running(void);

#endif