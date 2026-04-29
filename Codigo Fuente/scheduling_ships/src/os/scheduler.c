#include "scheduler.h"
#include "queue.h"
#include "../platform/interface.h"
#include <stdio.h>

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

static int is_better_edf(pcb_t* a, pcb_t* b) {
    // Earliest Deadline First: menor deadline absoluto es mejor
    return a->abs_deadline < b->abs_deadline;
}

// Admission test helpers (EDF)
#define EDF_UTIL_SCALE_PPM 1000000u

static int pcb_wcet_ticks(const pcb_t* pcb) {
    if (pcb == 0) return 0;
    return (pcb->wcet_ticks > 0) ? pcb->wcet_ticks : pcb->ship.remaining_time;
}

static int pcb_period_ticks(const pcb_t* pcb) {
    if (pcb == 0) return 0;
    if (pcb->period_ticks > 0) return pcb->period_ticks;
    return pcb->deadline;
}

static unsigned int edf_util_term_ppm(int wcet, int period) {
    if (wcet <= 0) return 0;
    if (period <= 0) return EDF_UTIL_SCALE_PPM + 1u;

    // ceil(wcet/period) en fixed-point PPM: ceil(wcet*scale/period)
    unsigned long long num = (unsigned long long)wcet * (unsigned long long)EDF_UTIL_SCALE_PPM;
    return (unsigned int)((num + (unsigned long long)period - 1ull) / (unsigned long long)period);
}

static unsigned int edf_total_util_ppm(pcb_t* running, pcb_t* extra) {
    unsigned long long total = 0;

    // running (si aplica)
    if (running != 0 && running->state == STATE_RUNNING) {
        int c = pcb_wcet_ticks(running);
        int t = pcb_period_ticks(running);
        total += edf_util_term_ppm(c, t);
    }

    // queued LEFT
    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % MAX_SHIPS;
        pcb_t* p = queue_left.data[idx];

        int c = pcb_wcet_ticks(p);
        int t = pcb_period_ticks(p);
        total += edf_util_term_ppm(c, t);
    }

    // queued RIGHT
    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % MAX_SHIPS;
        pcb_t* p = queue_right.data[idx];

        int c = pcb_wcet_ticks(p);
        int t = pcb_period_ticks(p);
        total += edf_util_term_ppm(c, t);
    }

    // extra (candidato)
    if (extra != 0) {
        int c = pcb_wcet_ticks(extra);
        int t = pcb_period_ticks(extra);
        total += edf_util_term_ppm(c, t);
    }

    if (total > 0xffffffffull) return 0xffffffffu;
    return (unsigned int)total;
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

int scheduler_submit(pcb_t* pcb, int now_ticks, pcb_t* running) {

    if (pcb == 0) return 0;

    // Para todas las políticas: en el arribo marcamos el release real.
    pcb->arrival_time = now_ticks;

    // Defaults WCET/period si el usuario no los configuró explícitamente.
    if (pcb->wcet_ticks <= 0) {
        pcb->wcet_ticks = pcb->ship.remaining_time;
    }
    if (pcb->period_ticks <= 0) {
        pcb->period_ticks = pcb->deadline;
    }

    if (current_policy == SHIP_SCHED_EDF) {

        // EDF correcto usa deadline absoluto.
        pcb->abs_deadline = pcb->arrival_time + pcb->deadline;

        // Test de utilización (D = T): U = sum(C_i / T_i) <= 1
        unsigned int util_ppm = edf_total_util_ppm(running, pcb);
        if (util_ppm > EDF_UTIL_SCALE_PPM) {
            char buffer[128];
            // Log: se rechaza para preservar garantías.
            snprintf(buffer, sizeof(buffer),
                "EDF REJECT ship=%d U=%u/%u",
                pcb->ship.id,
                util_ppm,
                EDF_UTIL_SCALE_PPM
            );
            platform_log(buffer);
            return 0;
        }
    }

    scheduler_add(pcb);
    return 1;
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

// EDF (Earliest Deadline First)
static pcb_t* peek_edf() {

    pcb_t* best = 0;

    // LEFT
    for (int i = 0; i < queue_left.size; i++) {
        int idx = (queue_left.front + i) % MAX_SHIPS;
        pcb_t* p = queue_left.data[idx];

        if (best == 0 || is_better_edf(p, best)) {
            best = p;
        }
    }

    // RIGHT
    for (int i = 0; i < queue_right.size; i++) {
        int idx = (queue_right.front + i) % MAX_SHIPS;
        pcb_t* p = queue_right.data[idx];

        if (best == 0 || is_better_edf(p, best)) {
            best = p;
        }
    }

    return best;
}

static pcb_t* select_edf() {

    pcb_t* best = peek_edf();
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

        case SHIP_SCHED_FIFO:
            return peek_fifo();

        case SHIP_SCHED_PRIORITY:
            return peek_priority();

        case SHIP_SCHED_SJF:
            return peek_sjf();

        case SHIP_SCHED_SRTN:
            return peek_srtn();

        case SHIP_SCHED_EDF:
            return peek_edf();

        case SHIP_SCHED_RR:
            return peek_fifo();

        default:
            return 0;
    }
}

pcb_t* scheduler_select_next(void) {

    switch (current_policy) {

        case SHIP_SCHED_FIFO:
            return select_fifo();

        case SHIP_SCHED_PRIORITY:
            return select_priority();

        case SHIP_SCHED_SJF:
            return select_sjf();

        case SHIP_SCHED_SRTN:
            return select_srtn();

        case SHIP_SCHED_EDF:
            return select_edf();
        
        case SHIP_SCHED_RR:
            return select_fifo();

        default:
            return 0;
    }
}