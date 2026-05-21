#include "os/ship_queue.h"

#include <stdlib.h>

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

void ship_queue_init(ship_queue_t* queue) {
    if (queue == 0) return;

    queue->head = 0;
    queue->tail = 0;
    queue->size = 0;
}

void ship_queue_destroy(ship_queue_t* queue) {
    if (queue == 0) return;

    ship_queue_clear(queue);
}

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

int ship_queue_is_empty(const ship_queue_t* queue) {
    return queue == 0 || queue->size == 0;
}

int ship_queue_size(const ship_queue_t* queue) {
    if (queue == 0) return 0;

    return queue->size;
}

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

ship_t* ship_queue_pop_front(ship_queue_t* queue) {
    if (ship_queue_is_empty(queue)) return 0;

    ship_queue_node_t* node = queue->head;
    ship_t* ship = node->ship;

    ship_queue_remove_node(queue, node);

    return ship;
}

ship_t* ship_queue_peek_front(const ship_queue_t* queue) {
    if (ship_queue_is_empty(queue)) return 0;

    return queue->head->ship;
}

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