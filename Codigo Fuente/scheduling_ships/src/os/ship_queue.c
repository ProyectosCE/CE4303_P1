/**
 * @file ship_queue.c
 * @brief Implementacion de colas dobles para administrar barcos listos y en espera.
 *
 * La cola mantiene una lista doblemente enlazada de barcos y soporta insercion,
 * extraccion, busqueda por mejor candidato y copias auxiliares para la interfaz.
 */

#include "os/ship_queue.h"

#include <stdlib.h>

/**
 * @brief Crea un nodo de cola para un barco dado.
 * @param ship Barco que almacenara el nodo.
 * @return Nodo creado o NULL si fallo la reserva.
 */
static ship_queue_node_t* ship_queue_create_node(ship_t* ship) {
    if (ship == 0) return 0;

    ship_queue_node_t* node =
        (ship_queue_node_t*)malloc(sizeof(ship_queue_node_t));

    if (node == 0) {
        return 0;
    }

    node->ship = ship;
    node->next = 0;
    node->prev = 0;

    return node;
}

/**
 * @brief Elimina un nodo de la cola y actualiza punteros extremos.
 * @param queue Cola propietaria del nodo.
 * @param node Nodo a retirar.
 */
static void ship_queue_remove_node(
    ship_queue_t* queue,
    ship_queue_node_t* node
) {
    if (queue == 0 || node == 0) return;

    if (node->prev != 0) {
        node->prev->next = node->next;
    } else {
        queue->head = node->next;
    }

    if (node->next != 0) {
        node->next->prev = node->prev;
    } else {
        queue->tail = node->prev;
    }

    node->ship = 0;
    node->next = 0;
    node->prev = 0;

    free(node);

    if (queue->size > 0) {
        queue->size--;
    }

    if (queue->size == 0) {
        queue->head = 0;
        queue->tail = 0;
    }
}

/**
 * @brief Inicializa una cola vacia.
 * @param queue Cola a inicializar.
 */
void ship_queue_init(ship_queue_t* queue) {
    if (queue == 0) return;

    queue->head = 0;
    queue->tail = 0;
    queue->size = 0;
}

/**
 * @brief Destruye una cola liberando sus nodos.
 * @param queue Cola a destruir.
 */
void ship_queue_destroy(ship_queue_t* queue) {
    if (queue == 0) return;

    ship_queue_clear(queue);
}

/**
 * @brief Elimina todos los nodos de la cola.
 * @param queue Cola a limpiar.
 */
void ship_queue_clear(ship_queue_t* queue) {
    if (queue == 0) return;

    ship_queue_node_t* current = queue->head;

    while (current != 0) {
        ship_queue_node_t* next = current->next;

        current->ship = 0;
        current->next = 0;
        current->prev = 0;

        free(current);

        current = next;
    }

    queue->head = 0;
    queue->tail = 0;
    queue->size = 0;
}

/**
 * @brief Indica si la cola esta vacia.
 * @param queue Cola a consultar.
 * @return 1 si no contiene nodos.
 */
int ship_queue_is_empty(const ship_queue_t* queue) {
    return queue == 0 || queue->size == 0;
}

/**
 * @brief Devuelve la cantidad de elementos almacenados.
 * @param queue Cola a consultar.
 * @return Cantidad de nodos en la cola.
 */
int ship_queue_size(const ship_queue_t* queue) {
    if (queue == 0) return 0;

    return queue->size;
}

/**
 * @brief Indica si un barco pertenece a una cola.
 * @param queue Cola a consultar.
 * @param ship Barco a buscar.
 * @return 1 si el barco esta presente.
 */
int ship_queue_contains(
    const ship_queue_t* queue,
    const ship_t* ship
) {
    if (queue == 0 || ship == 0) return 0;

    ship_queue_node_t* current = queue->head;

    while (current != 0) {
        if (current->ship == ship) {
            return 1;
        }

        current = current->next;
    }

    return 0;
}

/**
 * @brief Inserta un barco al final de la cola.
 * @param queue Cola de destino.
 * @param ship Barco a insertar.
 * @return 1 si la insercion fue correcta.
 */
int ship_queue_push_back(
    ship_queue_t* queue,
    ship_t* ship
) {
    if (queue == 0 || ship == 0) return 0;

    ship_queue_node_t* node = ship_queue_create_node(ship);

    if (node == 0) {
        return 0;
    }

    if (queue->tail == 0) {
        queue->head = node;
        queue->tail = node;
    } else {
        node->prev = queue->tail;
        queue->tail->next = node;
        queue->tail = node;
    }

    queue->size++;

    return 1;
}

/**
 * @brief Inserta un barco al inicio de la cola.
 * @param queue Cola de destino.
 * @param ship Barco a insertar.
 * @return 1 si la insercion fue correcta.
 */
int ship_queue_push_front(
    ship_queue_t* queue,
    ship_t* ship
) {
    if (queue == 0 || ship == 0) return 0;

    ship_queue_node_t* node = ship_queue_create_node(ship);

    if (node == 0) {
        return 0;
    }

    if (queue->head == 0) {
        queue->head = node;
        queue->tail = node;
    } else {
        node->next = queue->head;
        queue->head->prev = node;
        queue->head = node;
    }

    queue->size++;

    return 1;
}

/**
 * @brief Inserta un barco al final solo si aun no esta presente.
 * @param queue Cola de destino.
 * @param ship Barco a insertar.
 * @return 1 si el barco ya existia o fue agregado correctamente.
 */
int ship_queue_push_back_unique(
    ship_queue_t* queue,
    ship_t* ship
) {
    if (queue == 0 || ship == 0) return 0;

    if (ship_queue_contains(queue, ship)) {
        return 1;
    }

    return ship_queue_push_back(queue, ship);
}

/**
 * @brief Extrae y devuelve el primer barco de la cola.
 * @param queue Cola de origen.
 * @return Barco extraido o NULL si la cola esta vacia.
 */
ship_t* ship_queue_pop_front(ship_queue_t* queue) {
    if (ship_queue_is_empty(queue)) return 0;

    ship_queue_node_t* node = queue->head;
    ship_t* ship = node->ship;

    ship_queue_remove_node(queue, node);

    return ship;
}

/**
 * @brief Devuelve el primer barco sin retirarlo de la cola.
 * @param queue Cola de consulta.
 * @return Barco al frente de la cola o NULL si esta vacia.
 */
ship_t* ship_queue_peek_front(const ship_queue_t* queue) {
    if (ship_queue_is_empty(queue)) return 0;

    return queue->head->ship;
}

/**
 * @brief Elimina la primera aparicion de un barco en la cola.
 * @param queue Cola a modificar.
 * @param ship Barco a retirar.
 * @return 1 si el barco fue encontrado y eliminado.
 */
int ship_queue_remove(
    ship_queue_t* queue,
    ship_t* ship
) {
    if (queue == 0 || ship == 0) return 0;

    ship_queue_node_t* current = queue->head;

    while (current != 0) {
        if (current->ship == ship) {
            ship_queue_remove_node(queue, current);
            return 1;
        }

        current = current->next;
    }

    return 0;
}

/**
 * @brief Busca el mejor barco segun una funcion de comparacion.
 * @param queue Cola a consultar.
 * @param better Funcion de comparacion entre candidatos.
 * @param ctx Contexto opcional para la comparacion.
 * @return Barco mejor clasificado o NULL si no hay candidatos.
 */
ship_t* ship_queue_peek_best(
    const ship_queue_t* queue,
    ship_queue_better_fn better,
    void* ctx
) {
    if (queue == 0 || better == 0 || queue->size == 0) {
        return 0;
    }

    ship_t* best = 0;
    ship_queue_node_t* current = queue->head;

    while (current != 0) {
        ship_t* candidate = current->ship;

        if (candidate != 0) {
            if (best == 0 || better(candidate, best, ctx)) {
                best = candidate;
            }
        }

        current = current->next;
    }

    return best;
}

/**
 * @brief Busca y extrae el mejor barco segun una funcion de comparacion.
 * @param queue Cola a consultar.
 * @param better Funcion de comparacion entre candidatos.
 * @param ctx Contexto opcional para la comparacion.
 * @return Barco mejor clasificado retirado de la cola, o NULL si no hay candidatos.
 */
ship_t* ship_queue_remove_best(
    ship_queue_t* queue,
    ship_queue_better_fn better,
    void* ctx
) {
    if (queue == 0 || better == 0 || queue->size == 0) {
        return 0;
    }

    ship_t* best = 0;
    ship_queue_node_t* best_node = 0;

    ship_queue_node_t* current = queue->head;

    while (current != 0) {
        ship_t* candidate = current->ship;

        if (candidate != 0) {
            if (best == 0 || better(candidate, best, ctx)) {
                best = candidate;
                best_node = current;
            }
        }

        current = current->next;
    }

    if (best_node == 0) {
        return 0;
    }

    ship_queue_remove_node(queue, best_node);

    return best;
}

/**
 * @brief Copia las prioridades iniciales de los primeros elementos de la cola.
 * @param queue Cola de origen.
 * @param out_priorities Arreglo de salida.
 * @param max_count Cantidad maxima de elementos a copiar.
 * @return Cantidad de prioridades copiadas.
 */
int ship_queue_copy_first_priorities(
    const ship_queue_t* queue,
    int* out_priorities,
    int max_count
) {
    if (out_priorities == 0 || max_count <= 0) {
        return 0;
    }

    for (int i = 0; i < max_count; i++) {
        out_priorities[i] = 0;
    }

    if (queue == 0) {
        return 0;
    }

    int copied = 0;

    ship_queue_node_t* node = queue->head;
     
    while (node != 0 && copied < max_count) {
          if (node->ship != 0) {
              out_priorities[copied] = node->ship->spec.priority;
              copied++;
          }
     
          node = node->next;
     }

    return copied;
}