#include "io/leds_cola.h"

#include "os/os_log.h"
#include "os/os_sync.h"
#include "platform/interface.h"

#include <string.h>

/**
 * @file leds_cola.c
 * @brief Gestión de LEDs que representan las colas de barcos.
 *
 * Este módulo mantiene snapshots locales con el último estado de las colas
 * (left/right) y provee funciones para inicializar, actualizar y leer esos
 * snapshots de forma segura entre tareas/hilos usando un mutex.
 *
 * La salida física se delega en la abstracción `platform_leds_*`.
 */

static os_mutex_t g_leds_cola_mutex;
static int g_leds_cola_mutex_ready = 0;
static int g_leds_cola_initialized = 0;

static leds_cola_snapshot_t g_last_left;
static leds_cola_snapshot_t g_last_right;

static void leds_cola_init_mutex_once(void) {
    /**
     * @brief Inicializa el mutex interno la primera vez que se necesita.
     *
     * Esta función es idempotente; crea `g_leds_cola_mutex` usando la API OS
     * y marca `g_leds_cola_mutex_ready` cuando se inicializa correctamente.
     */
    if (g_leds_cola_mutex_ready) {
        return;
    }

    if (os_mutex_init(&g_leds_cola_mutex)) {
        g_leds_cola_mutex_ready = 1;
    }
}

/**
 * @brief Inicializa el subsistema de LEDs de cola.
 *
 * - Inicializa el mutex si hace falta.
 * - Resetea los snapshots locales a cero.
 * - Inicializa el hardware mediante `platform_leds_init`.
 *
 * Es idempotente: si ya fue inicializado retorna inmediatamente.
 */
void leds_cola_init(void) {
    if (g_leds_cola_initialized) {
        return;
    }

    leds_cola_init_mutex_once();

    if (g_leds_cola_mutex_ready) {
        os_mutex_lock(&g_leds_cola_mutex);
    }

    memset(&g_last_left, 0, sizeof(g_last_left));
    memset(&g_last_right, 0, sizeof(g_last_right));

    if (g_leds_cola_mutex_ready) {
        os_mutex_unlock(&g_leds_cola_mutex);
    }

    platform_leds_init();

    g_leds_cola_initialized = 1;

    os_log_info("LEDS_COLA: initialized");
}

/**
 * @brief Actualiza el estado de las colas y escribe los LEDs físicos.
 *
 * Copia las prioridades desde el `snapshot` entrante hacia snapshots locales
 * protegidos por mutex y delega la escritura física a
 * `platform_leds_write_queues`.
 *
 * @param snapshot Puntero al snapshot de entrada con prioridades y contadores.
 */
void leds_cola_update(
    const cola_leds_snapshot_t* snapshot
) {
    if (snapshot == 0) return;

    leds_cola_init();

    leds_cola_snapshot_t left;
    leds_cola_snapshot_t right;

    for (int i = 0; i < LEDS_COLA_MAX_POS; i++) {
        left.priority[i] = snapshot->left_priorities[i];
        right.priority[i] = snapshot->right_priorities[i];
    }

    if (g_leds_cola_mutex_ready) {
        os_mutex_lock(&g_leds_cola_mutex);
    }

    g_last_left = left;
    g_last_right = right;

    if (g_leds_cola_mutex_ready) {
        os_mutex_unlock(&g_leds_cola_mutex);
    }

    platform_leds_write_queues(
        right.priority,
        left.priority,
        LEDS_COLA_MAX_POS
    );

    os_log_info(
        "LEDS_COLA: intr=%d left=%d right=%d active=%d blocked=%d completed=%d/%d direction=%s prioL=[%d,%d,%d,%d] prioR=[%d,%d,%d,%d]",
        snapshot->intrusion_active,
        snapshot->ready_left_count,
        snapshot->ready_right_count,
        snapshot->active_count,
        snapshot->blocked_count,
        snapshot->completed_count,
        snapshot->total_ships,
        ship_direction_to_string(snapshot->active_direction),
        left.priority[0],
        left.priority[1],
        left.priority[2],
        left.priority[3],
        right.priority[0],
        right.priority[1],
        right.priority[2],
        right.priority[3]
    );
}

/**
 * @brief Recupera los snapshots actualmente almacenados.
 *
 * Copia de forma segura los snapshots internos a los parámetros de salida.
 * Asegura inicialización previa si es necesario.
 *
 * @param left_out Puntero donde se escribirá el snapshot izquierdo.
 * @param right_out Puntero donde se escribirá el snapshot derecho.
 * @return 0 en éxito, -1 si algún parámetro es NULL.
 */
int leds_cola_get_snapshots(
    leds_cola_snapshot_t* left_out,
    leds_cola_snapshot_t* right_out
) {
    if (left_out == 0 || right_out == 0) {
        return -1;
    }

    leds_cola_init();

    if (g_leds_cola_mutex_ready) {
        os_mutex_lock(&g_leds_cola_mutex);
    }

    *left_out = g_last_left;
    *right_out = g_last_right;

    if (g_leds_cola_mutex_ready) {
        os_mutex_unlock(&g_leds_cola_mutex);
    }

    return 0;
}