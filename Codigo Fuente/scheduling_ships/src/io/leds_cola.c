#include "io/leds_cola.h"

#include "os/os_log.h"
#include "../platform/interface.h"

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#endif

static int leds_inited = 0;

static leds_cola_snapshot_t g_left_snapshot;
static leds_cola_snapshot_t g_right_snapshot;

#if defined(ARDUINO)
static TaskHandle_t g_left_task_handle = 0;
static TaskHandle_t g_right_task_handle = 0;

static StaticTask_t g_left_task_tcb;
static StaticTask_t g_right_task_tcb;

#define LEDS_COLA_TASK_STACK_WORDS \
    ((LEDS_COLA_TASK_STACK_BYTES + sizeof(StackType_t) - 1) / sizeof(StackType_t))

static StackType_t g_left_task_stack[LEDS_COLA_TASK_STACK_WORDS];
static StackType_t g_right_task_stack[LEDS_COLA_TASK_STACK_WORDS];

static SemaphoreHandle_t g_leds_mutex = 0;

static int g_left_arg = LEDS_COLA_LEFT;
static int g_right_arg = LEDS_COLA_RIGHT;
#endif

static int snapshots_equal(
    const leds_cola_snapshot_t* a,
    const leds_cola_snapshot_t* b
) {
    if (a == 0 || b == 0) return 0;

    for (int i = 0; i < LEDS_COLA_MAX_POS; i++) {
        if (a->pwm[i] != b->pwm[i]) {
            return 0;
        }
    }

    return 1;
}

static void copy_snapshot(
    leds_cola_snapshot_t* dst,
    const leds_cola_snapshot_t* src
) {
    if (dst == 0 || src == 0) return;

    for (int i = 0; i < LEDS_COLA_MAX_POS; i++) {
        dst->pwm[i] = src->pwm[i];
    }
}

static void leds_cola_apply_strip(
    leds_cola_side_t side,
    const leds_cola_snapshot_t* snapshot
) {
    if (snapshot == 0) return;

    /*
     * Mapeo lógico:
     * LEFT usa posiciones globales 0..3
     * RIGHT usa posiciones globales 4..7
     *
     * Aquí se llama al backend de plataforma.
     * Ajustá el nombre exacto de la función según tu platform/interface.h.
     */
    for (int i = 0; i < LEDS_COLA_MAX_POS; i++) {
        int global_index = (side == LEDS_COLA_LEFT) ? i : (i + LEDS_COLA_MAX_POS);
        int duty = snapshot->pwm[i];

        if (duty < 0) duty = 0;
        if (duty > 255) duty = 255;

        platform_leds_set(global_index, duty);
    }
}

void leds_cola_init(void) {
    if (leds_inited) return;

    platform_leds_init();

    for (int i = 0; i < LEDS_COLA_MAX_POS; i++) {
        g_left_snapshot.pwm[i] = 0;
        g_right_snapshot.pwm[i] = 0;
    }

#if defined(ARDUINO)
    if (g_leds_mutex == 0) {
        g_leds_mutex = xSemaphoreCreateMutex();
    }
#endif

    leds_inited = 1;
}

#if defined(ARDUINO)
static void leds_cola_task(void* arg) {
    int side = *((int*)arg);
    leds_cola_snapshot_t local;

    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        if (g_leds_mutex != 0) {
            xSemaphoreTake(g_leds_mutex, portMAX_DELAY);
        }

        if (side == LEDS_COLA_LEFT) {
            copy_snapshot(&local, &g_left_snapshot);
        } else {
            copy_snapshot(&local, &g_right_snapshot);
        }

        if (g_leds_mutex != 0) {
            xSemaphoreGive(g_leds_mutex);
        }

        leds_cola_apply_strip((leds_cola_side_t)side, &local);
    }
}
#endif

void leds_cola_start_tasks(
    const leds_cola_task_config_t* config
) {
    leds_cola_init();

#if defined(ARDUINO)
    int core_id = 1;
    int priority = 1;

    if (config != 0) {
        core_id = config->core_id;
        priority = config->priority;
    }

    if (core_id < 0) {
        core_id = 1;
    }

    if (priority <= 0) {
        priority = 1;
    }

    if (g_left_task_handle == 0) {
        g_left_task_handle = xTaskCreateStaticPinnedToCore(
            leds_cola_task,
            "led_left",
            LEDS_COLA_TASK_STACK_BYTES,
            &g_left_arg,
            priority,
            g_left_task_stack,
            &g_left_task_tcb,
            core_id
        );
    }

    if (g_right_task_handle == 0) {
        g_right_task_handle = xTaskCreateStaticPinnedToCore(
            leds_cola_task,
            "led_right",
            LEDS_COLA_TASK_STACK_BYTES,
            &g_right_arg,
            priority,
            g_right_task_stack,
            &g_right_task_tcb,
            core_id
        );
    }
#endif
}

void leds_cola_publish_snapshots(
    const leds_cola_snapshot_t* left,
    const leds_cola_snapshot_t* right
) {
    if (left == 0 || right == 0) return;

    leds_cola_init();

    int notify_left = 0;
    int notify_right = 0;

#if defined(ARDUINO)
    if (g_leds_mutex != 0) {
        xSemaphoreTake(g_leds_mutex, portMAX_DELAY);
    }
#endif

    if (!snapshots_equal(&g_left_snapshot, left)) {
        copy_snapshot(&g_left_snapshot, left);
        notify_left = 1;
    }

    if (!snapshots_equal(&g_right_snapshot, right)) {
        copy_snapshot(&g_right_snapshot, right);
        notify_right = 1;
    }

#if defined(ARDUINO)
    if (g_leds_mutex != 0) {
        xSemaphoreGive(g_leds_mutex);
    }

    if (notify_left && g_left_task_handle != 0) {
        xTaskNotifyGive(g_left_task_handle);
    }

    if (notify_right && g_right_task_handle != 0) {
        xTaskNotifyGive(g_right_task_handle);
    }
#else
    if (notify_left) {
        leds_cola_apply_strip(LEDS_COLA_LEFT, left);
    }

    if (notify_right) {
        leds_cola_apply_strip(LEDS_COLA_RIGHT, right);
    }
#endif
}