/**
 * @file leds_cola.c
 * @brief Renderizado del estado de colas (izquierda/derecha) en LEDs.
 *
 * @details
 * Este módulo implementa una capa de salida (IO) que refleja el estado de las
 * colas del scheduler usando una tira de LEDs por cada lado:
 * - LEFT: cola de barcos que entran por la izquierda.
 * - RIGHT: cola de barcos que entran por la derecha.
 *
 * El OS publica “snapshots” (arreglos de PWM/prioridad por posición) y una(s)
 * tarea(s) de actualización aplica esos snapshots al backend de plataforma
 * (`platform_leds_set`).
 *
 * Concurrencia:
 * - En ESP32/FreeRTOS se protege el snapshot con un mutex.
 * - En simulación POSIX el backend ULT suele ser suficiente, pero el snapshot
 *   igual se maneja como dato compartido.
 */

#include "io/leds_cola.h"

#include "os/os_log.h"
#include "../platform/interface.h"

#include <ul_thread.h>
#include <ul_thread_backend.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#endif

static int leds_inited = 0;

static leds_cola_snapshot_t g_left_snapshot;
static leds_cola_snapshot_t g_right_snapshot;

/* TCB lógico común para ESP32 y POSIX */
static ul_thread_t g_left_thread;
static ul_thread_t g_right_thread;

static int g_left_thread_created = 0;
static int g_right_thread_created = 0;

static int g_left_arg = LEDS_COLA_LEFT;
static int g_right_arg = LEDS_COLA_RIGHT;

#if defined(ARDUINO)
static StaticTask_t g_left_task_tcb;
static StaticTask_t g_right_task_tcb;

#define LEDS_COLA_TASK_STACK_WORDS \
    ((LEDS_COLA_TASK_STACK_BYTES + sizeof(StackType_t) - 1) / sizeof(StackType_t))

static StackType_t g_left_task_stack[LEDS_COLA_TASK_STACK_WORDS];
static StackType_t g_right_task_stack[LEDS_COLA_TASK_STACK_WORDS];

static SemaphoreHandle_t g_leds_mutex = 0;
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
    /*
     * La lógica está correcta:
     *   LEFT  = cola izquierda
     *   RIGHT = cola derecha
     *
     * Pero físicamente los LEDs están invertidos.
     * Por eso se invierte solamente el mapeo físico:
     *
     *   cola izquierda lógica  -> LEDs físicos 4..7
     *   cola derecha lógica    -> LEDs físicos 0..3
     */
    int global_index = (side == LEDS_COLA_LEFT)
        ? (i + LEDS_COLA_MAX_POS)
        : i;

    int duty = snapshot->pwm[i];

    if (duty < 0) duty = 0;
    if (duty > 255) duty = 255;

    platform_leds_set(global_index, duty);
}
}

/**
 * @brief Inicializa el subsistema de LEDs de cola.
 *
 * @details
 * - Inicializa el backend de plataforma (`platform_leds_init`).
 * - Inicializa snapshots a “todo apagado”.
 * - En ESP32 crea el mutex que protege el acceso a snapshots.
 *
 * Esta función es idempotente.
 */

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

/**
 * @brief **[HILO LED]** Copia snapshot bajo mutex y aplica a NeoPixel/simulación.
 */
static void leds_cola_task(void* arg) {
    int side = *((int*)arg);
    leds_cola_snapshot_t local;

    for (;;) {
        ul_thread_backend_sleep_until_wake();

        if (ul_thread_backend_should_stop()) {
            break;
        }

#if defined(ARDUINO)
        if (g_leds_mutex != 0) {
            xSemaphoreTake(g_leds_mutex, portMAX_DELAY);
        }
#endif

        if (side == LEDS_COLA_LEFT) {
            copy_snapshot(&local, &g_left_snapshot);
        } else {
            copy_snapshot(&local, &g_right_snapshot);
        }

#if defined(ARDUINO)
        if (g_leds_mutex != 0) {
            xSemaphoreGive(g_leds_mutex);
        }
#endif

        leds_cola_apply_strip((leds_cola_side_t)side, &local);
    }
}

/**
 * @brief Crea e inicia las tareas de actualización de LEDs (LEFT/RIGHT).
 *
 * @details
 * Se crean dos tareas lógicas (ULT) que duermen hasta ser notificadas.
 * Cuando se despiertan, copian el snapshot actual del lado correspondiente y
 * lo aplican al hardware/simulación.
 *
 * @param config Config opcional (core/priority). Si es `NULL` se usan defaults.
 */

void leds_cola_start_tasks(
    const leds_cola_task_config_t* config
) {
    leds_cola_init();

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

#if defined(ARDUINO)
    void* left_stack = g_left_task_stack;
    void* right_stack = g_right_task_stack;
    void* left_tcb = &g_left_task_tcb;
    void* right_tcb = &g_right_task_tcb;
#else
    void* left_stack = 0;
    void* right_stack = 0;
    void* left_tcb = 0;
    void* right_tcb = 0;
#endif

    if (!g_left_thread_created) {
        ul_thread_init(&g_left_thread, 1001, priority, 0);
        g_left_thread.entry = leds_cola_task;
        g_left_thread.arg = &g_left_arg;

        /* [CREACIÓN DE HILO] Tarea dedicada cola izquierda. */
        g_left_thread_created = ul_thread_backend_create_static_pinned(
            &g_left_thread,
            "led_left",
            LEDS_COLA_TASK_STACK_BYTES,
            priority,
            core_id,
            left_stack,
            left_tcb
        );
    }

    if (!g_right_thread_created) {
        ul_thread_init(&g_right_thread, 1002, priority, 0);
        g_right_thread.entry = leds_cola_task;
        g_right_thread.arg = &g_right_arg;

        /* [CREACIÓN DE HILO] Tarea dedicada cola derecha. */
        g_right_thread_created = ul_thread_backend_create_static_pinned(
            &g_right_thread,
            "led_right",
            LEDS_COLA_TASK_STACK_BYTES,
            priority,
            core_id,
            right_stack,
            right_tcb
        );
    }
}


/**
 * @brief Actualiza snapshots globales; en ESP32 bajo `g_leds_mutex` y wake de tareas.
 */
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
#endif

    if (notify_left && g_left_thread_created) {
        ul_thread_backend_wake(&g_left_thread);
    }

    if (notify_right && g_right_thread_created) {
        ul_thread_backend_wake(&g_right_thread);
    }
}

/**
 * @brief Obtiene una copia consistente de los snapshots actuales.
 *
 * @param left_out  Destino para snapshot LEFT.
 * @param right_out Destino para snapshot RIGHT.
 * @return `0` si ok, `-1` si argumentos inválidos.
 */

int leds_cola_get_snapshots(
    leds_cola_snapshot_t* left_out,
    leds_cola_snapshot_t* right_out
) {
    if (left_out == 0 || right_out == 0) {
        return -1;
    }

#if defined(ARDUINO)
    if (g_leds_mutex != 0) {
        xSemaphoreTake(g_leds_mutex, portMAX_DELAY);
    }
#endif

    copy_snapshot(left_out, &g_left_snapshot);
    copy_snapshot(right_out, &g_right_snapshot);

#if defined(ARDUINO)
    if (g_leds_mutex != 0) {
        xSemaphoreGive(g_leds_mutex);
    }
#endif

    return 0;
}