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
void scheduler_add(pcb_t* pcb) {

    pcb->state = STATE_READY;

    if (pcb->ship.direction == DIR_LEFT) {
        queue_enqueue(&queue_left, pcb);
        platform_log("Enqueue LEFT");
    } else {
        queue_enqueue(&queue_right, pcb);
        platform_log("Enqueue RIGHT");
    }
}

// FIFO
static pcb_t* schedule_fifo() {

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
static pcb_t* schedule_priority() {

    pcb_t* best = 0;
    int best_prio = -1;

    // LEFT
    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % MAX_SHIPS;
        pcb_t* p = queue_left.data[idx];

        if (p->ship.priority > best_prio) {
            best = p;
            best_prio = p->ship.priority;
        }
    }

    // RIGHT
    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % MAX_SHIPS;
        pcb_t* p = queue_right.data[idx];

        if (p->ship.priority > best_prio) {
            best = p;
            best_prio = p->ship.priority;
        }
    }

    if (best == 0) return 0;

    queue_t* q = (best->ship.direction == DIR_LEFT) ? &queue_left : &queue_right;

    for (int i = 0; i < q->size; i++) {
        int idx = (q->front + i) % MAX_SHIPS;

        if (q->data[idx] == best) {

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
pcb_t* scheduler_next() {

    switch (current_policy) {

        case SCHED_FIFO:
            return schedule_fifo();

        case SCHED_PRIORITY:
            return schedule_priority();

        default:
            return 0;
    }
}