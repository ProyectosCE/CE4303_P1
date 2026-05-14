#ifndef IO_LEDS_COLA_H
#define IO_LEDS_COLA_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef LEDS_COLA_MAX_POS
#define LEDS_COLA_MAX_POS 4
#endif

#ifndef LEDS_COLA_TASK_STACK_BYTES
#define LEDS_COLA_TASK_STACK_BYTES 4096
#endif

typedef enum {
    LEDS_COLA_LEFT = 0,
    LEDS_COLA_RIGHT = 1
} leds_cola_side_t;

typedef struct {
    int pwm[LEDS_COLA_MAX_POS];
} leds_cola_snapshot_t;

typedef struct {
    int core_id;
    int priority;
} leds_cola_task_config_t;

void leds_cola_init(void);

void leds_cola_start_tasks(
    const leds_cola_task_config_t* config
);

void leds_cola_publish_snapshots(
    const leds_cola_snapshot_t* left,
    const leds_cola_snapshot_t* right
);

#ifdef __cplusplus
}
#endif

#endif