/**
 * @file app.c
 * @brief Orquestacion principal de la aplicacion y del scheduler.
 *
 * Este modulo enlaza configuracion, scheduler, sincronizacion y UI. Tambien
 * administra la simulacion en tiempo real, la creacion de barcos en ejecucion
 * y el manejo de intrusion y apagado controlado.
 */

#include "os/app.h"

#include "os/app_config.h"
#include "os/app_config_loader.h"
#include "os/os_log.h"
#include "os/scheduler/ship_scheduler_factory.h"

#include "os/os_sync.h"
#include "io/io_snapshot.h"

#include "platform/interface.h"

#include <string.h>

#ifndef APP_DEFAULT_CONFIG_PATH
    #if defined(ARDUINO)
        #define APP_DEFAULT_CONFIG_PATH "/app_config.json"
    #else
        #define APP_DEFAULT_CONFIG_PATH "data/app_config.json"
    #endif
#endif

/**
 * @brief Configuracion global cargada para la instancia actual de la app.
 */
static app_config_t g_app_config;
static ship_scheduler_t g_app_scheduler;
static os_mutex_t g_app_mutex;
static int g_app_mutex_ready = 0;
static int g_app_initialized = 0;
static int g_app_config_loaded = 0;
static int g_app_shutdown_requested = 0;

static os_mutex_t g_intrusion_mutex;
static int g_intrusion_mutex_ready = 0;
static int g_intrusion_active = 0;


static int g_runtime_p1_speed_index = 0;
static int g_runtime_p2_speed_index = 0;

/**
 * @brief Reinicia el selector de multiplicadores de velocidad en tiempo de ejecucion.
 */
static void app_runtime_speed_picker_reset(void) {
    /*
     * Runtime:
     * - priority 1 alterna entre 1 y 2
     * - priority 2 alterna entre 3 y 4
     * - priority 3 siempre 5
     *
     * Así no se rompe la jerarquía:
     * p1 < p2 < p3.
     */
    g_runtime_p1_speed_index = 0;
    g_runtime_p2_speed_index = 0;
}

/**
 * @brief Selecciona el multiplicador de velocidad para barcos generados en runtime.
 * @param priority Prioridad del barco nuevo.
 * @return Multiplicador de velocidad asociado a esa prioridad.
 */
static int app_pick_runtime_speed_multiplier(
    int priority
) {
    if (priority == 1) {
        static const int options[] = { 1, 2 };

        int value =
            options[g_runtime_p1_speed_index % 2];

        g_runtime_p1_speed_index++;

        return value;
    }

    if (priority == 2) {
        static const int options[] = { 3, 4 };

        int value =
            options[g_runtime_p2_speed_index % 2];

        g_runtime_p2_speed_index++;

        return value;
    }

    if (priority == 3) {
        return 5;
    }

    return 1;
}

/**
 * @brief Determina el deadline relativo de un barco creado durante la ejecucion.
 * @param period_ticks Periodo solicitado por el comando de creacion.
 * @return Deadline relativo a usar para la nueva instancia.
 */
static int app_deadline_for_runtime_ship(
    int period_ticks
) {
    if (g_app_config.canal.max_crossing_time_ticks > 0) {
        return g_app_config.canal.max_crossing_time_ticks;
    }

    if (period_ticks > 0) {
        return period_ticks;
    }

    return g_app_config.canal.position_count;
}

static void app_intrusion_mutex_init_once(void);
static void app_set_intrusion_active(int active);
static void app_apply_intrusion_to_scheduler(int active);

/**
 * @brief Inicializa la aplicacion usando la ruta por defecto de configuracion.
 * @return 1 si la carga y el arranque fueron correctos, 0 en caso contrario.
 */
int app_init(void) {
    return app_init_from_config_file(APP_DEFAULT_CONFIG_PATH);
}

/**
 * @brief Inicializa la aplicacion a partir de un archivo de configuracion.
 * @param config_path Ruta del archivo JSON a cargar.
 * @return 1 si todo el entorno pudo inicializarse correctamente.
 */
int app_init_from_config_file(
    const char* config_path
) {
    if (config_path == 0) {
        config_path = APP_DEFAULT_CONFIG_PATH;
    }

    if (g_app_initialized) {
        return 1;
    }

    if (!app_config_loader_load_from_file(config_path, &g_app_config)) {
        os_log_error("APP: could not load config file: %s", config_path);
        platform_signal_config_load_error();
        return 0;
    }

    g_app_config_loaded = 1;
    g_app_shutdown_requested = 0;

    app_runtime_speed_picker_reset();

    if (
        !ship_scheduler_factory_init_from_config(
            &g_app_scheduler,
            &g_app_config
        )
    ) {
        os_log_error("APP: could not initialize scheduler");

        platform_signal_scheduler_error();

        app_config_destroy(&g_app_config);
        g_app_config_loaded = 0;
        return 0;
    }

    g_app_initialized = 1;

    if (!g_app_mutex_ready) {
        if (!os_mutex_init(&g_app_mutex)) {
            os_log_error("APP: could not initialize mutex");
            return 0;
        }

        platform_signal_config_success();

        g_app_mutex_ready = 1;
    }

    app_set_intrusion_active(0);

    os_log_info("APP: initialized from config: %s", config_path);

    return 1;
}

/**
 * @brief Ejecuta un ciclo de la aplicacion y del scheduler si corresponde.
 */
void app_loop(void) {
    if (!g_app_initialized) {
        platform_delay_ms(20);
        return;
    }

    if (app_shutdown_requested()) {
        platform_delay_ms(20);
        return;
    }

    int should_sleep = 0;
    int tick_duration_ms = 0;

    os_mutex_lock(&g_app_mutex);

    if (!ship_scheduler_is_done(&g_app_scheduler)) {
        ship_scheduler_tick(&g_app_scheduler);

        tick_duration_ms =
            g_app_config.simulation.tick_duration_ms;

        should_sleep = 1;
    }

    os_mutex_unlock(&g_app_mutex);

    if (should_sleep && tick_duration_ms > 0) {
        platform_delay_ms(tick_duration_ms);
        return;
    }

    /*
     * Scheduler vacío:
     * NO se detiene el sistema.
     * Seguimos vivos para que io_task pueda recibir @CMD newBarco.
     */
    platform_delay_ms(20);
}

/**
 * @brief Indica si la simulacion ya termino por completo.
 * @return 1 si la app no esta inicializada o si el scheduler ya termino.
 */
int app_is_done(void) {
    if (!g_app_initialized) {
        return 1;
    }

    os_mutex_lock(&g_app_mutex);

    int done = ship_scheduler_is_done(&g_app_scheduler);

    os_mutex_unlock(&g_app_mutex);

    return done;
}

/**
 * @brief Libera todos los recursos retenidos por la aplicacion.
 */
void app_destroy(void) {

    app_set_intrusion_active(0);

    if (g_app_mutex_ready) {
        os_mutex_lock(&g_app_mutex);
    }

    if (g_app_initialized) {
        ship_scheduler_destroy(&g_app_scheduler);
        g_app_initialized = 0;
    }

    if (g_app_config_loaded) {
        app_config_destroy(&g_app_config);
        g_app_config_loaded = 0;
    }

    if (g_app_mutex_ready) {
        os_mutex_unlock(&g_app_mutex);
        os_mutex_destroy(&g_app_mutex);
        g_app_mutex_ready = 0;
    }
}

/**
 * @brief Ejecuta la aplicacion desde un archivo de configuracion hasta terminar.
 * @param config_path Ruta del JSON a cargar.
 * @param max_ticks Limite superior de iteraciones, o 0 para sin limite.
 * @return 1 si la simulacion finalizo correctamente, 0 si hubo error.
 */
int app_run_from_config_file(
    const char* config_path,
    int max_ticks
) {
    if (!app_init_from_config_file(config_path)) {
        return 0;
    }

    int loops = 0;

    while (!app_is_done()) {
        if (max_ticks > 0 && loops >= max_ticks) {
            os_log_warn("APP: max ticks reached: %d", max_ticks);
            app_destroy();
            return 0;
        }

        app_loop();
        loops++;
    }

    app_destroy();

    return 1;
}

/**
 * @brief Cuenta los barcos activos que permanecen bloqueados por posicion.
 * @return Cantidad de barcos bloqueados.
 */
static int app_count_blocked_active_ships(void) {
    int blocked = 0;

    for (int i = 0; i < g_app_scheduler.canal.max_active_ships; i++) {
        ship_t* ship = g_app_scheduler.canal.active_ships[i];

        if (ship != 0 && ship->state == SHIP_BLOCKED_BY_POSITION) {
            blocked++;
        }
    }

    return blocked;
}

/**
 * @brief Indica si un barco debe aparecer en el snapshot de OLED.
 * @param ship Barco candidato.
 * @return 1 si el barco esta dentro del canal o bloqueado por posicion.
 */
static int app_should_ship_be_visible_on_oled(
    const ship_t* ship
) {
    if (ship == 0) {
        return 0;
    }

    /*
     * Un barco bloqueado por posición sigue físicamente dentro del canal.
     * Por lo tanto DEBE verse en OLED.
     */
    return
        ship->state == SHIP_IN_CANAL ||
        ship->state == SHIP_BLOCKED_BY_POSITION;
}

/**
 * @brief Copia el estado actual de la aplicacion hacia un snapshot de UI.
 * @param out_snapshot Snapshot de salida.
 * @return 1 si el snapshot pudo llenarse correctamente.
 */
int app_copy_io_snapshot(
    io_snapshot_t* out_snapshot
) {
    if (out_snapshot == 0) {
        return 0;
    }

    memset(out_snapshot, 0, sizeof(*out_snapshot));

    if (!g_app_initialized) {
        return 0;
    }

    os_mutex_lock(&g_app_mutex);

    int ready_left =
        ship_queue_size(&g_app_scheduler.ready_left_queue);

    int ready_right =
        ship_queue_size(&g_app_scheduler.ready_right_queue);

    int blocked = app_count_blocked_active_ships();

    /*
     * Snapshot para LEDs de cola.
     */
    out_snapshot->cola_leds.ready_left_count = ready_left;
    out_snapshot->cola_leds.ready_right_count = ready_right;

    ship_queue_copy_first_priorities(
        &g_app_scheduler.ready_left_queue,
        out_snapshot->cola_leds.left_priorities,
        LEDS_COLA_MAX_POS
    );

    ship_queue_copy_first_priorities(
        &g_app_scheduler.ready_right_queue,
        out_snapshot->cola_leds.right_priorities,
        LEDS_COLA_MAX_POS
    );

    out_snapshot->cola_leds.active_count =
        g_app_scheduler.canal.active_count;

    out_snapshot->cola_leds.blocked_count = blocked;

    out_snapshot->cola_leds.completed_count =
        g_app_scheduler.completed_ships;

    out_snapshot->cola_leds.total_ships =
        g_app_scheduler.total_ships;

    out_snapshot->cola_leds.active_direction =
        g_app_scheduler.canal.active_direction;

    /*
     * Snapshot base para OLED.
     */
    out_snapshot->canal_oled.current_tick =
        g_app_scheduler.current_tick;

    out_snapshot->canal_oled.scheduler_name =
        scheduler_kind_to_string(g_app_scheduler.kind);

    out_snapshot->canal_oled.flow_policy_name =
        flow_policy_to_string(g_app_scheduler.flow_control.policy);

    out_snapshot->canal_oled.active_direction =
        g_app_scheduler.canal.active_direction;

    out_snapshot->canal_oled.active_count =
        g_app_scheduler.canal.active_count;

    out_snapshot->canal_oled.max_active_ships =
        g_app_scheduler.canal.max_active_ships;

    out_snapshot->canal_oled.position_count =
        g_app_scheduler.canal.position_count;

    out_snapshot->canal_oled.ready_left_count =
        ready_left;

    out_snapshot->canal_oled.ready_right_count =
        ready_right;

    out_snapshot->canal_oled.completed_count =
        g_app_scheduler.completed_ships;

    out_snapshot->canal_oled.total_ships =
        g_app_scheduler.total_ships;

    /*
     * Snapshot de barcos visibles en canal.
     *
     * IMPORTANTE:
     * SHIP_BLOCKED_BY_POSITION también se copia porque el barco sigue
     * físicamente dentro del canal aunque no pueda avanzar.
     */
    out_snapshot->canal_oled.active_ships.count = 0;

    for (
        int i = 0;
        i < g_app_scheduler.canal.max_active_ships &&
        out_snapshot->canal_oled.active_ships.count < OLED_CANAL_MAX_SHIPS;
        i++
    ) {
        ship_t* ship = g_app_scheduler.canal.active_ships[i];

        if (!app_should_ship_be_visible_on_oled(ship)) {
            continue;
        }

        int idx = out_snapshot->canal_oled.active_ships.count;

        out_snapshot->canal_oled.active_ships.ships[idx].id =
            ship->id;

        out_snapshot->canal_oled.active_ships.ships[idx].direction =
            ship->spec.direction;

        out_snapshot->canal_oled.active_ships.ships[idx].priority =
            ship->spec.priority;

        out_snapshot->canal_oled.active_ships.ships[idx].speed =
            ship->spec.speed;

        out_snapshot->canal_oled.active_ships.ships[idx].canal_pos =
            ship->position_index;

        out_snapshot->canal_oled.active_ships.count++;
    }

    os_mutex_unlock(&g_app_mutex);

    int intrusion_active = app_get_intrusion_active();

    out_snapshot->intrusion_active = intrusion_active;
    out_snapshot->cola_leds.intrusion_active = intrusion_active;
    out_snapshot->canal_oled.intrusion_active = intrusion_active;

    return 1;
}

/**
 * @brief Inicializa el mutex que protege el estado de intrusion una sola vez.
 */
static void app_intrusion_mutex_init_once(void) {
    if (g_intrusion_mutex_ready) {
        return;
    }

    if (os_mutex_init(&g_intrusion_mutex)) {
        g_intrusion_mutex_ready = 1;
    }
}

/**
 * @brief Actualiza el estado global de intrusion en forma protegida.
 * @param active Valor a almacenar como estado de intrusion.
 */
static void app_set_intrusion_active(int active) {
    app_intrusion_mutex_init_once();

    if (g_intrusion_mutex_ready) {
        os_mutex_lock(&g_intrusion_mutex);
    }

    g_intrusion_active = active ? 1 : 0;

    if (g_intrusion_mutex_ready) {
        os_mutex_unlock(&g_intrusion_mutex);
    }
}

/**
 * @brief Propaga el estado de intrusion al scheduler de forma segura.
 * @param active Nuevo estado de intrusion.
 */
static void app_apply_intrusion_to_scheduler(int active) {
    if (!g_app_initialized || !g_app_mutex_ready) {
        return;
    }

    os_mutex_lock(&g_app_mutex);

    ship_scheduler_set_intrusion_active(
        &g_app_scheduler,
        active ? 1 : 0
    );

    os_mutex_unlock(&g_app_mutex);
}

/**
 * @brief Devuelve si la intrusion externa esta actualmente activa.
 * @return 1 si la intrusion esta activa, 0 en caso contrario.
 */
int app_get_intrusion_active(void) {
    int value = 0;

    app_intrusion_mutex_init_once();

    if (g_intrusion_mutex_ready) {
        os_mutex_lock(&g_intrusion_mutex);
    }

    value = g_intrusion_active ? 1 : 0;

    if (g_intrusion_mutex_ready) {
        os_mutex_unlock(&g_intrusion_mutex);
    }

    return value;
}

/**
 * @brief Maneja el cambio de intrusion reportado por el sensor de ultrasonido.
 * @param active Nuevo estado reportado por el sensor.
 */
void app_on_ultrasonic_intrusion_changed(int active) {
    int normalized = active ? 1 : 0;

    app_set_intrusion_active(normalized);

    app_apply_intrusion_to_scheduler(normalized);

    platform_status_led_set_intrusion_active(normalized);

    os_log_info(
        "APP: ultrasonic intrusion changed active=%d",
        normalized
    );
}

/**
 * @brief Solicita la creacion de un barco generado en tiempo de ejecucion.
 * @param direction Direccion de entrada al canal.
 * @param priority Prioridad del nuevo barco.
 * @param period_ticks Periodo requerido por la politica de tiempo real.
 * @param new_ship_id_out ID generado de salida, o NULL si no se desea.
 * @return 1 si el barco fue aceptado por la aplicacion, 0 en caso contrario.
 */
int app_request_new_ship(
    ship_direction_t direction,
    int priority,
    int period_ticks,
    int* new_ship_id_out
) {
    if (!g_app_initialized) {
        return 0;
    }

    if (
        direction != SHIP_DIRECTION_LTR &&
        direction != SHIP_DIRECTION_RTL
    ) {
        return 0;
    }

    if (priority < 1 || priority > 3) {
        return 0;
    }

    if (period_ticks <= 0) {
        return 0;
    }

    os_mutex_lock(&g_app_mutex);

    ship_spec_t spec;
    memset(&spec, 0, sizeof(spec));

    int speed_multiplier =
        app_pick_runtime_speed_multiplier(priority);

    spec.direction = direction;
    spec.priority = priority;

    /*
     * Arrival calculado en el momento real de llegada del comando.
     */
    spec.arrival_time_ticks = g_app_scheduler.current_tick;

    /*
     * La tarea del barco es cruzar todo el canal.
     */
    spec.wcet_ticks = g_app_config.canal.position_count;

    /*
     * Velocidad efectiva según prioridad.
     */
    spec.speed_multiplier = speed_multiplier;
    spec.speed = g_app_config.canal.speed * speed_multiplier;

    /*
     * EDF / RT:
     * El periodo sí viene del comando.
     * El deadline relativo viene del max_crossing_time global del canal.
     */
    spec.period_ticks = period_ticks;
    spec.deadline_ticks =
        app_deadline_for_runtime_ship(period_ticks);

    if (!ship_spec_validate(&spec)) {
        os_mutex_unlock(&g_app_mutex);

        os_log_error(
            "APP: rejected runtime ship direction=%s priority=%d period=%d speed=%d deadline=%d",
            ship_direction_to_string(direction),
            priority,
            period_ticks,
            spec.speed,
            spec.deadline_ticks
        );

        return 0;
    }

    if (
        !ship_scheduler_add_ship_from_spec(
            &g_app_scheduler,
            &spec
        )
    ) {
        os_mutex_unlock(&g_app_mutex);

        os_log_error(
            "APP: could not add runtime ship direction=%s priority=%d period=%d",
            ship_direction_to_string(direction),
            priority,
            period_ticks
        );

        return 0;
    }

    int new_id = g_app_scheduler.next_ship_id - 1;

    if (new_ship_id_out != 0) {
        *new_ship_id_out = new_id;
    }

    os_log_info(
        "APP: runtime ship created id=%d direction=%s priority=%d period=%d arrival=%d speed_multiplier=%d effective_speed=%d deadline=%d",
        new_id,
        ship_direction_to_string(direction),
        priority,
        period_ticks,
        spec.arrival_time_ticks,
        spec.speed_multiplier,
        spec.speed,
        spec.deadline_ticks
    );

    os_mutex_unlock(&g_app_mutex);

    return 1;
}

/**
 * @brief Solicita un cierre controlado de la aplicacion.
 * @return 1 si la solicitud fue registrada.
 */
int app_request_shutdown(void) {
    if (!g_app_initialized) {
        return 0;
    }

    os_mutex_lock(&g_app_mutex);

    if (!g_app_shutdown_requested) {
        /*
         * Cierre controlado:
         * - limpiar colas
         * - limpiar canal
         * - liberar barcos
         */
        ship_scheduler_clear_for_shutdown(&g_app_scheduler);

        g_app_shutdown_requested = 1;

        os_log_info("APP: shutdown requested by UI");
    }

    os_mutex_unlock(&g_app_mutex);

    return 1;
}

/**
 * @brief Indica si una solicitud de cierre ya fue registrada.
 * @return 1 si el cierre fue solicitado o si la app no esta inicializada.
 */
int app_shutdown_requested(void) {
    int value = 0;

    if (!g_app_initialized) {
        return 1;
    }

    os_mutex_lock(&g_app_mutex);

    value = g_app_shutdown_requested ? 1 : 0;

    os_mutex_unlock(&g_app_mutex);

    return value;
}