/**
 * @file platform_sim.c
 * @brief Implementación de la capa de plataforma para el entorno de simulación en PC.
 */

#include "platform/interface.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/**
 * @brief Escribe un mensaje en la salida estándar de la simulación.
 *
 * Esta implementación simula el canal de log de la plataforma objetivo usando
 * la consola del host.
 *
 * @param msg Mensaje a imprimir. Si es NULL, no realiza ninguna acción.
 */
void platform_log(const char* msg) {
    if (msg == 0) return;

    printf("%s\n", msg);
}

/**
 * @brief Suspende la ejecución durante una cantidad dada de milisegundos.
 *
 * @param ms Tiempo de espera en milisegundos.
 */
void platform_delay_ms(int ms) {
    if (ms <= 0) return;

    struct timespec request;
    request.tv_sec = ms / 1000;
    request.tv_nsec = (long)(ms % 1000) * 1000000L;

    (void)nanosleep(&request, 0);
}

/**
 * @brief Estado global de la dirección actual del canal en la simulación.
 */
static int g_platform_canal_direction = -1;

/**
 * @brief Actualiza la dirección del canal en la plataforma simulada.
 *
 * Además de guardar el estado local, propaga el valor al indicador visual de estado.
 *
 * @param direction Dirección del canal.
 */
void platform_set_canal_direction(int direction) {
    g_platform_canal_direction = direction;
    platform_status_led_set_canal_direction(direction);
}

/**
 * @brief Obtiene la dirección actual del canal almacenada por la plataforma simulada.
 *
 * @return int Dirección actual del canal.
 */
int platform_get_canal_direction(void) {
    return g_platform_canal_direction;
}

/**
 * @brief Inicializa el subsistema de archivos en la simulación.
 *
 * En PC no hay una capa LittleFS dedicada; la lectura se realiza directamente
 * sobre el sistema de archivos nativo.
 */
void platform_filesystem_init(void) {
    /*
     * En Linux no hay LittleFS.
     * El archivo se lee directamente desde el filesystem normal.
     */
}

/**
 * @brief Lee un archivo de texto completo en memoria.
 *
 * @param path Ruta del archivo de entrada.
 * @param out Buffer de salida donde se copiará el contenido.
 * @param out_len Tamaño total del buffer de salida.
 * @return int Cantidad de bytes leídos, o -1 en caso de error.
 */
int platform_read_text_file(
    const char* path,
    char* out,
    int out_len
) {
    if (path == 0 || out == 0 || out_len <= 1) {
        return -1;
    }

    FILE* file = fopen(path, "rb");

    if (file == 0) {
        return -1;
    }

    size_t total = fread(
        out,
        1u,
        (size_t)(out_len - 1),
        file
    );

    out[total] = '\0';

    fclose(file);

    return (int)total;
}

/**
 * @brief Inicializa la capa simulada de LEDs.
 */
void platform_leds_init(void) {
    platform_log("[SIM] platform_leds_init");
}

/**
 * @brief Establece el brillo virtual de un LED.
 *
 * En la simulación esta operación no tiene efecto físico y se ignoran los valores.
 *
 * @param index Índice del LED.
 * @param duty_0_255 Nivel de brillo entre 0 y 255.
 */
void platform_leds_set(
    int index,
    int duty_0_255
) {
    (void)index;
    (void)duty_0_255;
}

/**
 * @brief Inicializa la capa simulada del display OLED.
 */
void platform_oled_init(void) {
    platform_log("[SIM] platform_oled_init");
}

/**
 * @brief Comienza un nuevo frame de renderizado OLED.
 */
void platform_oled_begin_frame(void) {
}

/**
 * @brief Dibuja un bitmap en la pantalla OLED simulada.
 *
 * En esta implementación de PC la operación se descarta.
 */
void platform_oled_draw_bitmap(
    int x,
    int y,
    int w,
    int h,
    const unsigned char* bitmap
) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)bitmap;
}

/**
 * @brief Dibuja una línea horizontal en la pantalla OLED simulada.
 */
void platform_oled_draw_hline(
    int x,
    int y,
    int w
) {
    (void)x;
    (void)y;
    (void)w;
}

/**
 * @brief Finaliza el frame actual de renderizado OLED.
 */
void platform_oled_end_frame(void) {
}

/**
 * @brief Emite una señal visual/log de error al cargar la configuración.
 */
void platform_signal_config_load_error(void) {
    platform_log("[SIM] CONFIG LOAD ERROR: red 1s, orange x3, repeat");
}

/**
 * @brief Emite una señal visual/log de error del planificador.
 */
void platform_signal_scheduler_error(void) {
    platform_log("[SIM] SCHEDULER ERROR: red 1s, orange, blue, blue, repeat");
}

/**
 * @brief Emite una señal visual/log de carga exitosa de configuración.
 */
void platform_signal_config_success(void) {
    platform_log("[SIM] CONFIG SUCCESS: green 1s, blue x3");
}

/**
 * @brief Ejecuta la secuencia de prueba de salida de hardware simulada.
 */
void platform_test_hw_init_output(void) {
    platform_log("[SIM] HW_TEST: RIGHT strip one-by-one");
    platform_log("[SIM] HW_TEST: LEFT strip one-by-one");
    platform_log("[SIM] HW_TEST: both strips full ON");
    platform_log("[SIM] HW_TEST: both strips OFF");
}

/**
 * @brief Muestra el mensaje de arranque del OLED en la simulación.
 *
 * @param line1 Primera línea del mensaje.
 * @param line2 Segunda línea del mensaje.
 * @param line3 Tercera línea del mensaje.
 */
void platform_oled_show_boot_message(
    const char* line1,
    const char* line2,
    const char* line3
) {
    platform_log("[SIM] OLED boot message:");
    platform_log(line1 != 0 ? line1 : "");
    platform_log(line2 != 0 ? line2 : "");
    platform_log(line3 != 0 ? line3 : "");
}

/**
 * @brief Publica el estado de prioridades de las colas de LEDs.
 *
 * @param right_values Prioridades a mostrar en la cola derecha.
 * @param left_values Prioridades a mostrar en la cola izquierda.
 * @param count Número de elementos válidos en ambos arreglos.
 */
void platform_leds_write_queues(
    const int* right_values,
    const int* left_values,
    int count
) {
    if (right_values == 0 || left_values == 0 || count <= 0) {
        return;
    }

    printf("[SIM] LED_QUEUES: right_prio=[");

    for (int i = 0; i < count; i++) {
        printf("%s%d", (i == 0) ? "" : ",", right_values[i]);
    }

    printf("] left_prio=[");

    for (int i = 0; i < count; i++) {
        printf("%s%d", (i == 0) ? "" : ",", left_values[i]);
    }

    printf("]\n");
}

/**
 * @brief Dibuja texto en la pantalla OLED simulada.
 */
void platform_oled_draw_text(int x, int y, const char* text) {
    (void)x;
    (void)y;
    (void)text;
}

/**
 * @brief Dibuja una línea vertical en la pantalla OLED simulada.
 */
void platform_oled_draw_vline(int x, int y, int h) {
    (void)x;
    (void)y;
    (void)h;
}

/**
 * @brief Dibuja una caja en la pantalla OLED simulada.
 */
void platform_oled_draw_box(int x, int y, int w, int h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}

/**
 * @brief Dibuja un marco en la pantalla OLED simulada.
 */
void platform_oled_draw_frame(int x, int y, int w, int h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}

/**
 * @brief Inicia el subsistema ultrasónico en la simulación.
 */
void platform_ultrasonic_start(void) {
    platform_log("[SIM] platform_ultrasonic_start: disabled");
}

/**
 * @brief Inicia la secuencia de LEDs de estado en tiempo de ejecución.
 */
void platform_status_led_start_runtime(void) {
    platform_log("[SIM] STATUS_LED: runtime started");
}

/**
 * @brief Actualiza el indicador de intrusión en los LEDs de estado.
 *
 * @param active Valor de activación de la intrusión.
 */
void platform_status_led_set_intrusion_active(int active) {
    char msg[96];

    snprintf(
        msg,
        sizeof(msg),
        "[SIM] STATUS_LED: intrusion_active=%d",
        active ? 1 : 0
    );

    platform_log(msg);
}

/**
 * @brief Actualiza el indicador de dirección del canal en los LEDs de estado.
 *
 * @param direction Dirección actual del canal.
 */
void platform_status_led_set_canal_direction(int direction) {
    char msg[96];

    snprintf(
        msg,
        sizeof(msg),
        "[SIM] STATUS_LED: canal_direction=%d",
        direction
    );

    platform_log(msg);
}

/**
 * @brief Inicializa la comunicación serial simulada.
 */
void platform_serialcomm_init(void) {
    platform_log("[SIM] SERIAL_COMM: initialized");
}

/**
 * @brief Escribe una línea por la interfaz serial simulada.
 *
 * @param line Línea de texto a transmitir.
 * @return int 1 si la línea fue emitida, 0 si no había contenido.
 */
int platform_serialcomm_write_line(
    const char* line
) {
    if (line == 0) {
        return 0;
    }

    printf("%s\n", line);

    return 1;
}

/**
 * @brief Lee una línea desde la interfaz serial simulada.
 *
 * En la simulación de PC no se bloquea la entrada estándar.
 *
 * @param out Buffer de salida.
 * @param out_len Tamaño del buffer de salida.
 * @return int 0, ya que la lectura interactiva se encuentra deshabilitada.
 */
int platform_serialcomm_read_line(
    char* out,
    int out_len
) {
    (void)out;
    (void)out_len;

    /*
     * No bloqueamos stdin en simulación.
     * La lectura bidireccional real la haremos luego si se necesita.
     */
    return 0;
}

/**
 * @brief Señaliza visualmente una colisión fatal en las tiras LED.
 */
void platform_leds_signal_collision_error(void) {
    platform_log("[SIM] LED_STRIPS: COLLISION ERROR all red");
}

/**
 * @brief Muestra en el OLED el mensaje asociado a una colisión fatal.
 */
void platform_oled_show_collision_error(void) {
    platform_log("[SIM] OLED: EL sistema fallo, dos barcos colisionaron");
}

/**
 * @brief Emite la señal completa de colisión fatal en la plataforma simulada.
 *
 * @param ship_a_id Identificador del primer barco involucrado.
 * @param ship_b_id Identificador del segundo barco involucrado.
 * @param position Posición donde ocurrió la colisión.
 */
void platform_signal_collision_error(
    int ship_a_id,
    int ship_b_id,
    int position
) {
    char msg[160];

    snprintf(
        msg,
        sizeof(msg),
        "[SIM] COLLISION_FATAL: ship_a=%d ship_b=%d position=%d",
        ship_a_id,
        ship_b_id,
        position
    );

    platform_log(msg);
    platform_leds_signal_collision_error();
    platform_oled_show_collision_error();

    /*
     * En SIM no hacemos loop infinito para que el test pueda fallar/terminar.
     */
}

/**
 * @brief Inicia el subsistema ultrasónico de la plataforma simulada.
 */
void platform_ultrasonic_start(void) {
    platform_log("[SIM] ULTRASONIC: start");
}

/**
 * @brief Detiene el subsistema ultrasónico de la plataforma simulada.
 */
void platform_ultrasonic_stop(void) {
    platform_log("[SIM] ULTRASONIC: stop");
}