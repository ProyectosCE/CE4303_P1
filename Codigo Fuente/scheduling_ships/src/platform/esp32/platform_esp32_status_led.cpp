/**
 * @file platform_esp32_status_led.cpp
 * @brief Gestión del LED de estado interno (NeoPixel/Neopixel integrado) para ESP32.
 *
 * Esta unidad abstrae el comportamiento visual de estado del sistema usando
 * un único LED NeoPixel integrado (cuando está disponible). Provee funciones
 * para indicar dirección de canal, estado de intrusión y señales de error.
 *
 * Todas las funciones son seguras para llamar desde distintas tareas gracias
 * al uso opcional de un mutex FreeRTOS que protege el acceso al periférico
 * NeoPixel y al buffer de estado interno.
 */

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <stdint.h>

extern "C" {
    #include "../interface.h"
}

/**
 * @def INTERNAL_LED_PIN
 * @brief Pin del LED interno (valores por defecto según plataformas comunes).
 *
 * Si no existe un pin definido se usa -1 y todas las operaciones pasan a modo
 * "no-hardware" en el que se simula el tiempo de parpadeo con `delay()`.
 */
#ifndef INTERNAL_LED_PIN
    #if defined(RGB_BUILTIN)
        #define INTERNAL_LED_PIN RGB_BUILTIN
    #elif defined(PIN_NEOPIXEL)
        #define INTERNAL_LED_PIN PIN_NEOPIXEL
    #elif defined(NEOPIXEL_PIN)
        #define INTERNAL_LED_PIN NEOPIXEL_PIN
    #else
        #define INTERNAL_LED_PIN -1
    #endif
#endif

/**
 * @def INTERNAL_LED_INTENSITY
 * @brief Intensidad máxima usada para los colores del LED.
 */
#ifndef INTERNAL_LED_INTENSITY
#define INTERNAL_LED_INTENSITY 16
#endif

/*
 * Valores esperados para dirección de canal. Estos defines son adaptadores
 * que siguen el contrato interno del sistema; si los enums cambian, hay que
 * ajustar estas constantes.
 */
#ifndef STATUS_LED_DIR_LTR
#define STATUS_LED_DIR_LTR 0
#endif

#ifndef STATUS_LED_DIR_RTL
#define STATUS_LED_DIR_RTL 1
#endif

#ifndef STATUS_LED_DIR_NONE
#define STATUS_LED_DIR_NONE -1
#endif

/**@name Estado interno de la unidad
 * Variables estáticas que mantienen el estado y evitan repintados innecesarios.
 */
/**@{*/
static int g_status_led_initialized = 0; /**< Inicialización idempotente */
static int g_status_led_runtime_enabled = 0; /**< Habilita refresco runtime */

static int g_status_led_intrusion_active = 0; /**< Flag de intrusión */
static int g_status_led_canal_direction = STATUS_LED_DIR_NONE; /**< Dirección del canal */

static int g_status_led_last_color_valid = 0; /**< Cache del último color aplicado */
static uint32_t g_status_led_last_color = 0; /**< Último color usado (para evitar writes redundantes) */

static SemaphoreHandle_t g_status_led_mutex = 0; /**< Mutex opcional para proteger el NeoPixel */

static Adafruit_NeoPixel g_status_led(
    1,
    INTERNAL_LED_PIN,
    NEO_GRB + NEO_KHZ800
);
/**@}*/

/**
 * @brief Inicializa el subsistema de status LED la primera vez que se requiere.
 *
 * Esta función es idempotente. Si no hay hardware disponible (p. ej. pin < 0)
 * la función sale sin inicializar el periférico y el resto de funciones pasan a
 * un modo "no-hardware" que consume tiempo mediante `delay()` para mantener
 * compatibilidad temporal de los efectos visuales.
 */
static void status_led_init_once(void) {
    if (g_status_led_initialized) {
        return;
    }

    g_status_led_initialized = 1;

    if (INTERNAL_LED_PIN < 0) {
        /* No hay LED físico; todas las operaciones deben ser no-hardware. */
        return;
    }

    if (g_status_led_mutex == 0) {
        g_status_led_mutex = xSemaphoreCreateMutex();
    }

    g_status_led.begin();
    g_status_led.clear();
    g_status_led.show();

    g_status_led_last_color_valid = 0;
}

/* Funciones auxiliares para generar colores con la intensidad definida. */
static uint32_t status_led_color_red(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(v, 0, 0);
}

static uint32_t status_led_color_orange(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(v, v / 2, 0);
}

static uint32_t status_led_color_green(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(0, v, 0);
}

static uint32_t status_led_color_blue(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(0, 0, v);
}

static uint32_t status_led_color_white(void) {
    const int v = INTERNAL_LED_INTENSITY;
    return g_status_led.Color(v, v, v);
}

/**
 * @brief Aplica un color fijo al LED si es diferente del último aplicado.
 *
 * Evita operaciones físicas cuando el color no ha cambiado (ahorro de writes).
 * Protege el acceso al hardware con un mutex si este fue creado.
 */
static void status_led_set_fixed_color(uint32_t color) {
    status_led_init_once();

    if (INTERNAL_LED_PIN < 0) {
        return;
    }

    if (
        g_status_led_last_color_valid &&
        g_status_led_last_color == color
    ) {
        /* Mismo color que antes: nada que hacer. */
        return;
    }

    if (g_status_led_mutex != 0) {
        xSemaphoreTake(g_status_led_mutex, portMAX_DELAY);
    }

    g_status_led.setPixelColor(0, color);
    g_status_led.show();

    if (g_status_led_mutex != 0) {
        xSemaphoreGive(g_status_led_mutex);
    }

    g_status_led_last_color = color;
    g_status_led_last_color_valid = 1;
}

/**
 * @brief Calcula el color runtime según prioridad de señales.
 *
 * Prioridad: intrusión (blanco) > dirección LTR (verde) > dirección RTL (rojo)
 * > estado desconocido/vivo (azul).
 */
static uint32_t status_led_runtime_color(void) {
    /* Prioridad máxima visual: si hay intrusión, no importa la dirección. */
    if (g_status_led_intrusion_active) {
        return status_led_color_white();
    }

    if (g_status_led_canal_direction == STATUS_LED_DIR_LTR) {
        return status_led_color_green();
    }

    if (g_status_led_canal_direction == STATUS_LED_DIR_RTL) {
        return status_led_color_red();
    }

    /* Canal sin dirección / vacío / desconocido. Se mantiene encendido. */
    return status_led_color_blue();
}

/**
 * @brief Refresca el LED con el color runtime si el runtime está habilitado.
 */
static void status_led_refresh_runtime(void) {
    if (!g_status_led_runtime_enabled) {
        return;
    }

    status_led_set_fixed_color(
        status_led_runtime_color()
    );
}

/**
 * @brief Realiza un parpadeo simple: enciende-ms_on / apaga-ms_off.
 *
 * Cuando no hay hardware disponible simula el efecto consumiendo el tiempo
 * con `delay()` para mantener la sincronía visual esperada por otras tareas
 * (p. ej. secuencias de error que dependen de temporizaciones).
 */
static void status_led_blink_color(
    uint32_t color,
    int ms_on,
    int ms_off
) {
    status_led_init_once();

    if (INTERNAL_LED_PIN < 0) {
        /* Sin hardware: esperar el tiempo equivalente. */
        delay(ms_on + ms_off);
        return;
    }

    if (g_status_led_mutex != 0) {
        xSemaphoreTake(g_status_led_mutex, portMAX_DELAY);
    }

    g_status_led.setPixelColor(0, color);
    g_status_led.show();

    if (g_status_led_mutex != 0) {
        xSemaphoreGive(g_status_led_mutex);
    }

    delay(ms_on);

    if (g_status_led_mutex != 0) {
        xSemaphoreTake(g_status_led_mutex, portMAX_DELAY);
    }

    g_status_led.clear();
    g_status_led.show();

    if (g_status_led_mutex != 0) {
        xSemaphoreGive(g_status_led_mutex);
    }

    /* Forzamos que el siguiente set vuelva a pintar aunque sea el mismo color. */
    g_status_led_last_color_valid = 0;

    delay(ms_off);
}

/**
 * @brief Activa el modo runtime del LED de estado y realiza un primer refresco.
 */
extern "C" void platform_status_led_start_runtime(void) {
    status_led_init_once();

    g_status_led_runtime_enabled = 1;

    status_led_refresh_runtime();

    platform_log("STATUS_LED: runtime started");
}

/**
 * @brief Indica si hay una intrusión activa (cambia a blanco cuando es true).
 *
 * @param active Valor booleano (0/!=0) que marca si la intrusión está activa.
 */
extern "C" void platform_status_led_set_intrusion_active(int active) {
    g_status_led_intrusion_active = active ? 1 : 0;

    status_led_refresh_runtime();
}

/**
 * @brief Establece la dirección del canal para el indicador visual.
 *
 * @param direction Uno de `STATUS_LED_DIR_LTR`, `STATUS_LED_DIR_RTL` o `STATUS_LED_DIR_NONE`.
 */
extern "C" void platform_status_led_set_canal_direction(int direction) {
    g_status_led_canal_direction = direction;

    status_led_refresh_runtime();
}

/**
 * @brief Señal visual de error de carga de configuración.
 *
 * Esta función bloquea el sistema en un bucle infinito que alterna colores
 * para dejar una indicación visual clara del fallo. Se detiene el modo
 * runtime para evitar que otras señales sobrescriban la alarma.
 */
extern "C" void platform_signal_config_load_error(void) {
    g_status_led_runtime_enabled = 0;

    status_led_init_once();

    for (;;) {
        status_led_blink_color(status_led_color_red(), 1000, 250);

        for (int i = 0; i < 3; i++) {
            status_led_blink_color(status_led_color_orange(), 250, 180);
        }

        delay(1000);
    }
}

/**
 * @brief Señal visual para errores del scheduler (bucle infinito con patrón).
 */
extern "C" void platform_signal_scheduler_error(void) {
    g_status_led_runtime_enabled = 0;

    status_led_init_once();

    for (;;) {
        status_led_blink_color(status_led_color_red(), 1000, 250);
        status_led_blink_color(status_led_color_orange(), 250, 180);
        status_led_blink_color(status_led_color_blue(), 250, 180);
        status_led_blink_color(status_led_color_blue(), 250, 180);

        delay(1000);
    }
}

/**
 * @brief Señal visual de éxito al cargar configuración.
 *
 * Marca un patrón de parpadeos y no inicia el runtime: `main.cpp` controla
 * cuándo se inicia el runtime tras la confirmación de carga.
 */
extern "C" void platform_signal_config_success(void) {
    g_status_led_runtime_enabled = 0;

    status_led_init_once();

    status_led_blink_color(status_led_color_green(), 1000, 250);

    for (int i = 0; i < 3; i++) {
        status_led_blink_color(status_led_color_blue(), 250, 180);
    }

    /* No iniciamos runtime aquí automáticamente; lo hace main.cpp. */
}