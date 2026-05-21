/**
 * @file platform_esp32_ultrasonic.cpp
 * @brief Control y filtrado de sensor ultrasónico (HC-SR04 / HC-SR04P) en ESP32.
 *
 * Esta unidad implementa el disparo del trigger, la captura del pulso ECHO
 * mediante ISR, el cálculo de distancia y un filtro por ventana para determinar
 * si existe una intrusión próxima. Cuando el estado cambia (intrusión on/off)
 * se notifica a la capa `app` mediante la función @ref app_on_ultrasonic_intrusion_changed.
 *
 * La implementación evita bloqueos en ISRs: las mediciones se envían a una
 * cola desde la ISR y son consumidas por la tarea ultrasónica dedicada.
 */

#include <Arduino.h>

#include <driver/gpio.h>
#include <esp_cpu.h>
#include <esp32/clk.h>
#include <esp_intr_alloc.h>
#include <rom/ets_sys.h>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include <stdint.h>
#include <string.h>

extern "C" {
    #include "../interface.h"
}

/*
 * Este callback pertenece a la capa app/OS.
 *
 * Importante:
 * - Nunca se llama desde ISR.
 * - Solo se llama desde la tarea ultrasónica cuando el filtro confirma
 *   un cambio estable de estado.
 */
/**
 * @brief Callback hacia la capa app/OS cuando cambia el estado de intrusión.
 *
 * Nota: esta función NO se llama desde ISR; siempre se invoca desde la tarea
 * ultrasónica cuando se confirma un cambio estable.
 *
 * @param active 1 si hay intrusión, 0 si no.
 */
extern "C" void app_on_ultrasonic_intrusion_changed(int active);

/*
 * HC-SR04P / HC-SR04
 *
 * TRIGGER:
 *   salida digital.
 *
 * ECHO:
 *   entrada digital con interrupción por flancos.
 *
 * El pulso HIGH en ECHO representa el tiempo de vuelo.
 */

#ifndef ULTRASONIC_TRIGGER_PIN
#define ULTRASONIC_TRIGGER_PIN -1
#endif

#ifndef ULTRASONIC_ECHO_PIN
#define ULTRASONIC_ECHO_PIN -1
#endif

#ifndef ULTRASONIC_NEAR_THRESHOLD_CM
#define ULTRASONIC_NEAR_THRESHOLD_CM 8
#endif

#ifndef ULTRASONIC_CLEAR_THRESHOLD_CM
#define ULTRASONIC_CLEAR_THRESHOLD_CM 10
#endif

#ifndef ULTRASONIC_FILTER_WINDOW
#define ULTRASONIC_FILTER_WINDOW 10
#endif

#ifndef ULTRASONIC_NEAR_MIN_HITS
#define ULTRASONIC_NEAR_MIN_HITS 6
#endif

#ifndef ULTRASONIC_CLEAR_MIN_HITS
#define ULTRASONIC_CLEAR_MIN_HITS 6
#endif

#ifndef ULTRASONIC_MEASURE_PERIOD_MS
#define ULTRASONIC_MEASURE_PERIOD_MS 60
#endif

#ifndef ULTRASONIC_ECHO_TIMEOUT_MS
#define ULTRASONIC_ECHO_TIMEOUT_MS 10
#endif

#ifndef ULTRASONIC_TASK_STACK_BYTES
#define ULTRASONIC_TASK_STACK_BYTES 4096
#endif

#ifndef ULTRASONIC_TASK_PRIORITY
#define ULTRASONIC_TASK_PRIORITY 2
#endif

#ifndef ULTRASONIC_TASK_CORE
#define ULTRASONIC_TASK_CORE 1
#endif

/*
 * Protección defensiva.
 *
 * Si alguien configura valores inválidos en build_flags, evitamos
 * ventanas imposibles de procesar.
 */
#if ULTRASONIC_FILTER_WINDOW <= 0
#error "ULTRASONIC_FILTER_WINDOW must be > 0"
#endif

#if ULTRASONIC_NEAR_MIN_HITS <= 0
#error "ULTRASONIC_NEAR_MIN_HITS must be > 0"
#endif

#if ULTRASONIC_CLEAR_MIN_HITS <= 0
#error "ULTRASONIC_CLEAR_MIN_HITS must be > 0"
#endif

static TaskHandle_t g_ultrasonic_task_handle = 0;
static QueueHandle_t g_ultrasonic_echo_queue = 0;

static volatile int g_ultrasonic_started = 0;
static volatile int g_ultrasonic_running = 0;

static volatile uint32_t g_echo_start_ccount = 0;
static volatile int g_echo_wait_falling = 0;

static uint32_t g_cycles_per_us = 0;
static volatile int g_ultrasonic_intrusion_active = 0;

static float g_ultrasonic_window[ULTRASONIC_FILTER_WINDOW];
static int g_ultrasonic_window_index = 0;

/**
 * @brief Inicializa la ventana de filtrado con valores "lejanos" por defecto.
 *
 * Se usan 1000.0f como valor sentinel que representa "sin respuesta / lejos".
 */
static void ultrasonic_window_init(void) {
    for (int i = 0; i < ULTRASONIC_FILTER_WINDOW; i++) {
        g_ultrasonic_window[i] = 1000.0f;
    }

    g_ultrasonic_window_index = 0;
}

/**
 * @brief Inserta una nueva medición en la ventana circular de filtrado.
 *
 * @param distance_cm Distancia medida en centímetros.
 */
static void ultrasonic_window_push(float distance_cm) {
    g_ultrasonic_window[g_ultrasonic_window_index] = distance_cm;

    g_ultrasonic_window_index++;

    if (g_ultrasonic_window_index >= ULTRASONIC_FILTER_WINDOW) {
        g_ultrasonic_window_index = 0;
    }
}

/**
 * @brief Cuenta cuántas lecturas de la ventana están por debajo/por encima de umbrales.
 *
 * Este conteo se usa para aplicar histéresis y decidir transiciones de estado.
 *
 * @param near_hits_out Puntero para recibir el número de lecturas <= umbral near.
 * @param clear_hits_out Puntero para recibir el número de lecturas >= umbral clear.
 */
static void ultrasonic_window_count_hits(
    int* near_hits_out,
    int* clear_hits_out
) {
    int near_hits = 0;
    int clear_hits = 0;

    for (int i = 0; i < ULTRASONIC_FILTER_WINDOW; i++) {
        const float d = g_ultrasonic_window[i];

        if (d <= (float)ULTRASONIC_NEAR_THRESHOLD_CM) {
            near_hits++;
        }

        if (d >= (float)ULTRASONIC_CLEAR_THRESHOLD_CM) {
            clear_hits++;
        }
    }

    if (near_hits_out != 0) {
        *near_hits_out = near_hits;
    }

    if (clear_hits_out != 0) {
        *clear_hits_out = clear_hits;
    }
}

/**
 * @brief Convierte ciclos de CPU (ccount) a distancia en centímetros.
 *
 * Se basa en la relación cycles/us calculada durante el arranque y en la
 * constante empírica del HC-SR04 (≈58us por cm ida y vuelta).
 *
 * @param cycles Número de ciclos medidos durante el pulso ECHO.
 * @return Distancia en centímetros o -1.0f si no se puede calcular.
 */
static float ultrasonic_cycles_to_distance_cm(uint32_t cycles) {
    if (g_cycles_per_us == 0) {
        return -1.0f;
    }

    const float duration_us =
        (float)cycles / (float)g_cycles_per_us;

    /* HC-SR04/HC-SR04P: distancia_cm ≈ duration_us / 58 */
    return duration_us / 58.0f;
}

/**
 * @brief Genera el pulso TRIGGER requerido por el sensor ultrasónico.
 *
 * Emite un pulso de 10us según la especificación del HC-SR04.
 */
static void ultrasonic_trigger_pulse(void) {
    if (ULTRASONIC_TRIGGER_PIN < 0) {
        return;
    }

    gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 0);
    ets_delay_us(2);

    gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 1);
    ets_delay_us(10);

    gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 0);
}

/**
 * @brief Vacía la cola de ECHO descartando mediciones antiguas.
 *
 * Esto evita que lecturas antiguas contaminen la siguiente medida útil.
 */
static void ultrasonic_flush_echo_queue(void) {
    if (g_ultrasonic_echo_queue == 0) {
        return;
    }

    uint32_t discarded = 0;

    while (
        xQueueReceive(
            g_ultrasonic_echo_queue,
            &discarded,
            0
        ) == pdTRUE
    ) {
        /* Se descartan mediciones viejas. */
    }
}

/**
 * @brief Notifica a la capa superior que cambió el estado de intrusión.
 *
 * Registra en el log un mensaje compacto con resumen y llama al callback de
 * la aplicación para que esta pueda reaccionar (p. ej. señalización externa).
 *
 * @param new_active Nuevo estado de intrusión (1=activo, 0=inactivo).
 * @param last_distance_cm Última distancia medida que provocó el cambio.
 * @param near_hits Número de hits dentro de la ventana que estaban cerca.
 * @param clear_hits Número de hits dentro de la ventana que estaban lejos.
 */
static void ultrasonic_notify_intrusion_changed(
    int new_active,
    float last_distance_cm,
    int near_hits,
    int clear_hits
) {
    g_ultrasonic_intrusion_active = new_active ? 1 : 0;

    if (new_active) {
        platform_log("ULTRASONIC: intrusion ACTIVE");
    } else {
        platform_log("ULTRASONIC: intrusion CLEAR");
    }

    /* Log adicional compacto para depuración (solo en cambios de estado). */
    char msg[160];

    snprintf(
        msg,
        sizeof(msg),
        "ULTRASONIC: state=%d distance=%.2fcm near_hits=%d/%d clear_hits=%d/%d",
        new_active ? 1 : 0,
        (double)last_distance_cm,
        near_hits,
        ULTRASONIC_FILTER_WINDOW,
        clear_hits,
        ULTRASONIC_FILTER_WINDOW
    );

    platform_log(msg);

    app_on_ultrasonic_intrusion_changed(new_active ? 1 : 0);
}

/**
 * @brief Actualiza el estado de intrusión aplicando el filtro y la histéresis.
 *
 * Inserta la nueva medición en la ventana, cuenta hits y decide la transición
 * aplicando los mínimos configurados para activar/limpiar una intrusión.
 *
 * @param distance_cm Medida más reciente en centímetros.
 */
static void ultrasonic_update_intrusion_state(
    float distance_cm
) {
    ultrasonic_window_push(distance_cm);

    int near_hits = 0;
    int clear_hits = 0;

    ultrasonic_window_count_hits(
        &near_hits,
        &clear_hits
    );

    const int current_active =
        g_ultrasonic_intrusion_active ? 1 : 0;

    int new_active = current_active;

    if (!current_active) {
        if (near_hits >= ULTRASONIC_NEAR_MIN_HITS) {
            new_active = 1;
        }
    } else {
        /* Histéresis: Para limpiar la intrusión, pedimos lecturas lejos. */
        if (clear_hits >= ULTRASONIC_CLEAR_MIN_HITS) {
            new_active = 0;
        }
    }

    if (new_active != current_active) {
        ultrasonic_notify_intrusion_changed(
            new_active,
            distance_cm,
            near_hits,
            clear_hits
        );
    }
}

/**
 * @brief ISR asociado al pin ECHO que mide bordes y envía ciclos a la cola.
 *
 * - En rising edge guarda el contador actual para marcar el inicio del pulso.
 * - En falling edge calcula la duración en ciclos y la envía a la cola.
 *
 * Esta función está marcada con `IRAM_ATTR` para ser segura desde ISR.
 */
static void IRAM_ATTR ultrasonic_echo_isr(void* arg) {
    const gpio_num_t pin = (gpio_num_t)(intptr_t)arg;
    const int level = gpio_get_level(pin);

    const uint32_t now_ccount = esp_cpu_get_ccount();

    if (level) {
        /* Rising edge: empieza pulso ECHO. */
        g_echo_start_ccount = now_ccount;
        g_echo_wait_falling = 1;
        return;
    }

    /* Falling edge: termina pulso ECHO. */
    if (!g_echo_wait_falling) {
        return;
    }

    const uint32_t cycles =
        now_ccount - g_echo_start_ccount;

    g_echo_wait_falling = 0;

    BaseType_t higher_priority_task_woken = pdFALSE;

    if (g_ultrasonic_echo_queue != 0) {
        (void)xQueueSendFromISR(
            g_ultrasonic_echo_queue,
            &cycles,
            &higher_priority_task_woken
        );
    }

    if (higher_priority_task_woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

/**
 * @brief Realiza una medición simple: dispara trigger y espera un resultado.
 *
 * - Evita solapar pulsos si aún se espera el falling edge anterior.
 * - Vacia la cola antes de medir para asegurar que la medición es reciente.
 * - Si no hay respuesta dentro del timeout se devuelve un valor "lejos" (1000.0f).
 *
 * @return Distancia en cm medida o 1000.0f si no hubo respuesta válida.
 */
static float ultrasonic_measure_once(void) {
    /* Si se quedó esperando falling edge, no disparamos otra vez. Evita solapar pulsos. */
    if (g_echo_wait_falling) {
        return 1000.0f;
    }

    ultrasonic_flush_echo_queue();

    ultrasonic_trigger_pulse();

    uint32_t cycles = 0;

    if (
        g_ultrasonic_echo_queue != 0 &&
        xQueueReceive(
            g_ultrasonic_echo_queue,
            &cycles,
            pdMS_TO_TICKS(ULTRASONIC_ECHO_TIMEOUT_MS)
        ) == pdTRUE
    ) {
        float distance_cm =
            ultrasonic_cycles_to_distance_cm(cycles);

        if (distance_cm > 0.0f) {
            return distance_cm;
        }
    }

    /* Sin respuesta válida se interpreta como lejos. */
    return 1000.0f;
}


/**
 * @brief Bucle principal de la tarea ultrasónica.
 *
 * Ejecuta mediciones periódicas según `ULTRASONIC_MEASURE_PERIOD_MS` y actualiza
 * el estado de intrusión en cada ciclo.
 */
static void ultrasonic_task_main(void* arg) {
    (void)arg;

    ultrasonic_window_init();

    TickType_t last_wake = xTaskGetTickCount();

    platform_log("ULTRASONIC: task started");

    while (g_ultrasonic_running) {
        vTaskDelayUntil(
            &last_wake,
            pdMS_TO_TICKS(ULTRASONIC_MEASURE_PERIOD_MS)
        );

        if (!g_ultrasonic_running) {
            break;
        }

        const float distance_cm =
            ultrasonic_measure_once();

        ultrasonic_update_intrusion_state(distance_cm);
    }

    platform_log("ULTRASONIC: task stopped");

    g_ultrasonic_task_handle = 0;

    vTaskDelete(0);
}


/**
 * @brief Configura los pines GPIO para trigger y echo y adjunta la ISR.
 *
 * Devuelve 1 en caso de éxito, 0 en caso de error. Si el servicio ISR ya
 * estaba instalado no se considera un error fatal: se asume que otro módulo
 * puede haberlo hecho previamente.
 */
static int ultrasonic_configure_gpio(void) {
    if (
        ULTRASONIC_TRIGGER_PIN < 0 ||
        ULTRASONIC_ECHO_PIN < 0
    ) {
        platform_log("ULTRASONIC: disabled, invalid pins");
        return 0;
    }

    gpio_config_t trigger_config;
    memset(&trigger_config, 0, sizeof(trigger_config));

    trigger_config.pin_bit_mask =
        1ULL << ULTRASONIC_TRIGGER_PIN;
    trigger_config.mode = GPIO_MODE_OUTPUT;
    trigger_config.pull_up_en = GPIO_PULLUP_DISABLE;
    trigger_config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    trigger_config.intr_type = GPIO_INTR_DISABLE;

    if (gpio_config(&trigger_config) != ESP_OK) {
        platform_log("ULTRASONIC: could not configure TRIGGER pin");
        return 0;
    }

    gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 0);

    gpio_config_t echo_config;
    memset(&echo_config, 0, sizeof(echo_config));

    echo_config.pin_bit_mask =
        1ULL << ULTRASONIC_ECHO_PIN;
    echo_config.mode = GPIO_MODE_INPUT;
    echo_config.pull_up_en = GPIO_PULLUP_DISABLE;
    echo_config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    echo_config.intr_type = GPIO_INTR_ANYEDGE;

    if (gpio_config(&echo_config) != ESP_OK) {
        platform_log("ULTRASONIC: could not configure ECHO pin");
        return 0;
    }

    /* Si el ISR service ya estaba instalado, gpio_install_isr_service() puede fallar. */
    (void)gpio_install_isr_service(ESP_INTR_FLAG_IRAM);

    if (
        gpio_isr_handler_add(
            (gpio_num_t)ULTRASONIC_ECHO_PIN,
            ultrasonic_echo_isr,
            (void*)(intptr_t)ULTRASONIC_ECHO_PIN
        ) != ESP_OK
    ) {
        platform_log("ULTRASONIC: could not attach ECHO ISR");
        return 0;
    }

    return 1;
}

extern "C" void platform_ultrasonic_start(void) {
    if (g_ultrasonic_started) {
        return;
    }

    if (
        ULTRASONIC_TRIGGER_PIN < 0 ||
        ULTRASONIC_ECHO_PIN < 0
    ) {
        platform_log("ULTRASONIC: not started, pins disabled");
        return;
    }

    g_ultrasonic_started = 1;
    g_ultrasonic_running = 1;

    const uint32_t cpu_hz =
        (uint32_t)esp_clk_cpu_freq();

    g_cycles_per_us = cpu_hz / 1000000u;

    if (g_cycles_per_us == 0) {
        g_cycles_per_us = 1;
    }

    if (g_ultrasonic_echo_queue == 0) {
        g_ultrasonic_echo_queue =
            xQueueCreate(8, sizeof(uint32_t));
    }

    if (g_ultrasonic_echo_queue == 0) {
        g_ultrasonic_running = 0;
        g_ultrasonic_started = 0;

        platform_log("ULTRASONIC: could not create echo queue");
        return;
    }

    if (!ultrasonic_configure_gpio()) {
        g_ultrasonic_running = 0;
        g_ultrasonic_started = 0;
        return;
    }

    if (g_ultrasonic_task_handle == 0) {
        BaseType_t ok =
            xTaskCreatePinnedToCore(
                ultrasonic_task_main,
                "ultra",
                ULTRASONIC_TASK_STACK_BYTES,
                0,
                ULTRASONIC_TASK_PRIORITY,
                &g_ultrasonic_task_handle,
                ULTRASONIC_TASK_CORE
            );

        if (ok != pdPASS) {
            g_ultrasonic_running = 0;
            g_ultrasonic_started = 0;
            g_ultrasonic_task_handle = 0;

            gpio_intr_disable((gpio_num_t)ULTRASONIC_ECHO_PIN);
            gpio_isr_handler_remove((gpio_num_t)ULTRASONIC_ECHO_PIN);

            platform_log("ULTRASONIC: could not create task");
            return;
        }
    }

    char msg[192];

    snprintf(
        msg,
        sizeof(msg),
        "ULTRASONIC: started trigger=%d echo=%d near=%dcm clear=%dcm window=%d near_hits=%d clear_hits=%d period_ms=%d",
        ULTRASONIC_TRIGGER_PIN,
        ULTRASONIC_ECHO_PIN,
        ULTRASONIC_NEAR_THRESHOLD_CM,
        ULTRASONIC_CLEAR_THRESHOLD_CM,
        ULTRASONIC_FILTER_WINDOW,
        ULTRASONIC_NEAR_MIN_HITS,
        ULTRASONIC_CLEAR_MIN_HITS,
        ULTRASONIC_MEASURE_PERIOD_MS
    );

    platform_log(msg);
}

/**
 * @brief Detiene el subsistema ultrasónico y limpia recursos.
 *
 * Desactiva la interrupción, intenta permitir que la tarea salga por sí misma
 * y, si es necesario, la borra. Notifica la limpieza de intrusión a la capa app.
 */

extern "C" void platform_ultrasonic_stop(void) {
    if (
        !g_ultrasonic_started &&
        g_ultrasonic_task_handle == 0
    ) {
        return;
    }

    g_ultrasonic_running = 0;
    g_ultrasonic_started = 0;

    if (
        ULTRASONIC_TRIGGER_PIN >= 0 &&
        ULTRASONIC_ECHO_PIN >= 0
    ) {
        gpio_intr_disable((gpio_num_t)ULTRASONIC_ECHO_PIN);
        gpio_isr_handler_remove((gpio_num_t)ULTRASONIC_ECHO_PIN);

        gpio_set_level((gpio_num_t)ULTRASONIC_TRIGGER_PIN, 0);
    }

    g_echo_wait_falling = 0;
    g_echo_start_ccount = 0;

    ultrasonic_flush_echo_queue();

    /*
     * Se le da oportunidad a la tarea de salir sola.
     */
    if (g_ultrasonic_task_handle != 0) {
        platform_delay_ms(ULTRASONIC_MEASURE_PERIOD_MS + 20);
    }

    /*
     * Si por alguna razón la tarea no salió sola, se elimina.
     */
    if (g_ultrasonic_task_handle != 0) {
        TaskHandle_t handle = g_ultrasonic_task_handle;
        g_ultrasonic_task_handle = 0;
        vTaskDelete(handle);
    }

    g_ultrasonic_intrusion_active = 0;

    app_on_ultrasonic_intrusion_changed(0);

    platform_log("ULTRASONIC: stopped");
}