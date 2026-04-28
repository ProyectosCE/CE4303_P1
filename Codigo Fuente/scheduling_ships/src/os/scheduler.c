#include "scheduler.h"
#include "queue.h"
#include "../platform/interface.h"

// Colas
static queue_t queue_left;
static queue_t queue_right;

// Política actual
static sched_policy_t current_policy;

// FIFO alternado
static int last_direction = -1;

// INIT 
void scheduler_init(sched_policy_t policy) {
    queue_init(&queue_left);
    queue_init(&queue_right);
    current_policy = policy;
}

// ADD
void scheduler_add_ship(ship_t* ship) {

    ship->state = STATE_READY;

    if (ship->direction == DIR_LEFT) {
        queue_enqueue(&queue_left, ship);
        platform_log("Enqueue LEFT");
    } else {
        queue_enqueue(&queue_right, ship);
        platform_log("Enqueue RIGHT");
    }
}

// FCFS (FIFO)
static ship_t* schedule_fifo() {

    int left_empty = queue_is_empty(&queue_left);
    int right_empty = queue_is_empty(&queue_right);

    if (left_empty && right_empty) return 0;

    if (!left_empty && !right_empty) {

        if (last_direction == DIR_LEFT) {
            last_direction = DIR_RIGHT;
            return queue_dequeue(&queue_right);
        } else {
            last_direction = DIR_LEFT;
            return queue_dequeue(&queue_left);
        }
    }

    if (!left_empty) {
        last_direction = DIR_LEFT;
        return queue_dequeue(&queue_left);
    }

    last_direction = DIR_RIGHT;
    return queue_dequeue(&queue_right);
}

// PRIORITY 
static ship_t* schedule_priority() {

    ship_t* best = 0;
    int best_prio = -1;

    // Buscar mejor en LEFT
    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % MAX_SHIPS;
        ship_t* s = queue_left.data[idx];

        if (s->priority > best_prio) {
            best = s;
            best_prio = s->priority;
        }
    }

    // Buscar mejor en RIGHT
    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % MAX_SHIPS;
        ship_t* s = queue_right.data[idx];

        if (s->priority > best_prio) {
            best = s;
            best_prio = s->priority;
        }
    }

    if (best == 0) return 0;

    // Remover de su cola
    queue_t* q = (best->direction == DIR_LEFT) ? &queue_left : &queue_right;

    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % MAX_SHIPS;

        if (q->data[idx] == best) {

            // Shift manual (simple)
            for (int j = i; j < q->size - 1; j++) {
                int curr = (q->front + j) % MAX_SHIPS;
                int next = (q->front + j + 1) % MAX_SHIPS;
                q->data[curr] = q->data[next];
            }

            q->rear = (q->rear - 1 + MAX_SHIPS) % MAX_SHIPS;
            q->size--;
            break;
        }
    }

    return best;
}

// NEXT
ship_t* scheduler_next() {

    switch (current_policy) {

        case SCHED_FIFO:
            return schedule_fifo();

        case SCHED_PRIORITY:
            return schedule_priority();

        default:
            return 0;
    }
}