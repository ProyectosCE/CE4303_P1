#include "scheduler.h"
#include "queue.h"
#include "../platform/interface.h"

// Colas por dirección
static queue_t queue_left;
static queue_t queue_right;

// Política actual
static sched_policy_t current_policy;

// Para FIFO alternado
static int last_direction = -1;

// HELPERS
static int is_better_priority(pcb_t* a, pcb_t* b) {
    return a->ship.priority > b->ship.priority;
}

static int is_better_sjf(pcb_t* a, pcb_t* b) {
    return a->remaining_time < b->remaining_time;
}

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
static pcb_t* peek_fifo() {

    int left_empty = queue_is_empty(&queue_left);
    int right_empty = queue_is_empty(&queue_right);

    if (left_empty && right_empty) return 0;

    if (!left_empty && !right_empty) {

        if (last_direction == DIR_LEFT) {
            return queue_peek(&queue_right);
        } else {
            return queue_peek(&queue_left);
        }
    }

    if (!left_empty) return queue_peek(&queue_left);
    return queue_peek(&queue_right);
}

static pcb_t* select_fifo() {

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
static pcb_t* peek_priority() {

    pcb_t* best = 0;

    // LEFT
    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % MAX_SHIPS;
        pcb_t* p = queue_left.data[idx];

        if (best == 0 || is_better_priority(p, best)) {
            best = p;
        }
    }

    // RIGHT
    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % MAX_SHIPS;
        pcb_t* p = queue_right.data[idx];

        if (best == 0 || is_better_priority(p, best)) {
            best = p;
        }
    }

    return best;
}

static pcb_t* select_priority() {

    pcb_t* best = peek_priority();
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

// SJF
static pcb_t* peek_sjf() {

    pcb_t* best = 0;

    // LEFT
    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % MAX_SHIPS;
        pcb_t* p = queue_left.data[idx];

        if (best == 0 || is_better_sjf(p, best)) {
            best = p;
        }
    }

    // RIGHT
    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % MAX_SHIPS;
        pcb_t* p = queue_right.data[idx];

        if (best == 0 || is_better_sjf(p, best)) {
            best = p;
        }
    }

    return best;
}

static pcb_t* select_sjf() {

    pcb_t* best = peek_sjf();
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

// SRTN (Shortest Remaining Time Next)
static pcb_t* peek_srtn() {

    pcb_t* best = 0;

    // LEFT
    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % MAX_SHIPS;
        pcb_t* p = queue_left.data[idx];

        if (best == 0 || is_better_sjf(p, best)) {
            best = p;
        }
    }

    // RIGHT
    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % MAX_SHIPS;
        pcb_t* p = queue_right.data[idx];

        if (best == 0 || is_better_sjf(p, best)) {
            best = p;
        }
    }

    return best;
}

static pcb_t* select_srtn() {

    pcb_t* best = peek_srtn();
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

// PUBLIC API
pcb_t* scheduler_peek_best(void) {

    switch (current_policy) {

        case SCHED_FIFO:
            return peek_fifo();

        case SCHED_PRIORITY:
            return peek_priority();

        case SCHED_SJF:
            return peek_sjf();

        case SCHED_SRTN:
            return peek_srtn();

        case SCHED_RR:
            return peek_fifo();

        default:
            return 0;
    }
}

pcb_t* scheduler_select_next(void) {

    switch (current_policy) {

        case SCHED_FIFO:
            return select_fifo();

        case SCHED_PRIORITY:
            return select_priority();

        case SCHED_SJF:
            return select_sjf();

        case SCHED_SRTN:
            return select_srtn();
        
        case SCHED_RR:
            return select_fifo();

        default:
            return 0;
    }
}