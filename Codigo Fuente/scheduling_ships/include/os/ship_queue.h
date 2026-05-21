/**
 * @file ship_queue.h
 * @brief Declaraciones y estructuras para la gestión de colas de barcos.
 */

#ifndef OS_SHIP_QUEUE_H
#define OS_SHIP_QUEUE_H

#include "os/ship.h"

/**
 * @brief Función de comparación para determinar el mejor barco en la cola.
 *
 * @param candidate Barco candidato a evaluar.
 * @param current_best Barco actualmente considerado el mejor.
 * @param ctx Contexto adicional para la comparación.
 * @return int Valor positivo si el candidato es mejor, 0 si son iguales, negativo si el actual es mejor.
 */
typedef int (*ship_queue_better_fn)(
    const ship_t* candidate,
    const ship_t* current_best,
    void* ctx
);

/**
 * @brief Nodo de la cola de barcos.
 */
typedef struct ship_queue_node {
    ship_t* ship; /**< Puntero al barco almacenado en el nodo. */
    struct ship_queue_node* next; /**< Puntero al siguiente nodo en la cola. */
    struct ship_queue_node* prev; /**< Puntero al nodo anterior en la cola. */
} ship_queue_node_t;

/**
 * @brief Estructura que representa una cola de barcos.
 */
typedef struct {
    ship_queue_node_t* head; /**< Puntero al primer nodo de la cola. */
    ship_queue_node_t* tail; /**< Puntero al último nodo de la cola. */
    int size; /**< Número de barcos en la cola. */
} ship_queue_t;

/**
 * @brief Inicializa una cola de barcos.
 *
 * @param queue Puntero a la cola a inicializar.
 */
void ship_queue_init(ship_queue_t* queue);

/**
 * @brief Libera los recursos asociados a una cola de barcos.
 *
 * @param queue Puntero a la cola a destruir.
 */
void ship_queue_destroy(ship_queue_t* queue);

/**
 * @brief Limpia todos los elementos de una cola de barcos.
 *
 * @param queue Puntero a la cola a limpiar.
 */
void ship_queue_clear(ship_queue_t* queue);

/**
 * @brief Verifica si una cola de barcos está vacía.
 *
 * @param queue Puntero a la cola a verificar.
 * @return int 1 si la cola está vacía, 0 en caso contrario.
 */
int ship_queue_is_empty(const ship_queue_t* queue);

/**
 * @brief Obtiene el tamaño de una cola de barcos.
 *
 * @param queue Puntero a la cola.
 * @return int Número de barcos en la cola.
 */
int ship_queue_size(const ship_queue_t* queue);

/**
 * @brief Verifica si un barco está contenido en la cola.
 *
 * @param queue Puntero a la cola a verificar.
 * @param ship Puntero al barco a buscar.
 * @return int 1 si el barco está en la cola, 0 en caso contrario.
 */
int ship_queue_contains(
    const ship_queue_t* queue,
    const ship_t* ship
);

/**
 * @brief Agrega un barco al final de la cola.
 *
 * @param queue Puntero a la cola.
 * @param ship Puntero al barco a agregar.
 * @return int 0 si el barco fue agregado exitosamente, un valor negativo en caso de error.
 */
int ship_queue_push_back(
    ship_queue_t* queue,
    ship_t* ship
);

/**
 * @brief Agrega un barco al inicio de la cola.
 *
 * @param queue Puntero a la cola.
 * @param ship Puntero al barco a agregar.
 * @return int 0 si el barco fue agregado exitosamente, un valor negativo en caso de error.
 */
int ship_queue_push_front(
    ship_queue_t* queue,
    ship_t* ship
);

/**
 * @brief Agrega un barco al final de la cola si no está ya presente.
 *
 * @param queue Puntero a la cola.
 * @param ship Puntero al barco a agregar.
 * @return int 0 si el barco fue agregado exitosamente, un valor negativo en caso de error.
 */
int ship_queue_push_back_unique(
    ship_queue_t* queue,
    ship_t* ship
);

/**
 * @brief Elimina y devuelve el primer barco de la cola.
 *
 * @param queue Puntero a la cola.
 * @return ship_t* Puntero al barco eliminado, o NULL si la cola está vacía.
 */
ship_t* ship_queue_pop_front(ship_queue_t* queue);

/**
 * @brief Devuelve el primer barco de la cola sin eliminarlo.
 *
 * @param queue Puntero a la cola.
 * @return ship_t* Puntero al primer barco, o NULL si la cola está vacía.
 */
ship_t* ship_queue_peek_front(const ship_queue_t* queue);

/**
 * @brief Elimina un barco específico de la cola.
 *
 * @param queue Puntero a la cola.
 * @param ship Puntero al barco a eliminar.
 * @return int 0 si el barco fue eliminado exitosamente, un valor negativo en caso de error.
 */
int ship_queue_remove(
    ship_queue_t* queue,
    ship_t* ship
);

/**
 * @brief Devuelve el mejor barco de la cola según una función de comparación.
 *
 * @param queue Puntero a la cola.
 * @param better Función de comparación para determinar el mejor barco.
 * @param ctx Contexto adicional para la comparación.
 * @return ship_t* Puntero al mejor barco, o NULL si la cola está vacía.
 */
ship_t* ship_queue_peek_best(
    const ship_queue_t* queue,
    ship_queue_better_fn better,
    void* ctx
);

/**
 * @brief Elimina y devuelve el mejor barco de la cola según una función de comparación.
 *
 * @param queue Puntero a la cola.
 * @param better Función de comparación para determinar el mejor barco.
 * @param ctx Contexto adicional para la comparación.
 * @return ship_t* Puntero al mejor barco eliminado, o NULL si la cola está vacía.
 */
ship_t* ship_queue_remove_best(
    ship_queue_t* queue,
    ship_queue_better_fn better,
    void* ctx
);

/**
 * @brief Copia las prioridades de los primeros barcos de la cola en un arreglo.
 *
 * @param queue Puntero a la cola.
 * @param out_priorities Arreglo donde se almacenarán las prioridades.
 * @param max_count Número máximo de prioridades a copiar.
 * @return int Número de prioridades copiadas, o un valor negativo en caso de error.
 */
int ship_queue_copy_first_priorities(
    const ship_queue_t* queue,
    int* out_priorities,
    int max_count
);

#endif