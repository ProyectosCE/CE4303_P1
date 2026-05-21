#ifndef PLATFORM_INTERFACE_H
#define PLATFORM_INTERFACE_H

/**
 * @file interface.h
 * @brief API de abstracción de plataforma.
 *
 * @details
 * Esta interfaz separa la lógica del OS (C puro) de la implementación específica
 * de la plataforma (ESP32 o simulación en PC).
 *
 * Reglas:
 * - El OS solo puede usar estas funciones (no Serial/delay/printf directos).
 * - La plataforma implementa estas funciones en el target correspondiente.
 */

// Logging
/**
 * @brief Emite un mensaje de log.
 *
 * @details
 * En ESP32 típicamente imprime por Serial.
 * En SIM típicamente imprime por stdout.
 */
void platform_log(const char* msg);

// Tiempo
/**
 * @brief Bloquea/espera una cantidad de milisegundos.
 *
 * @details
 * En ESP32 delega a `delay(ms)`.
 * En SIM delega a un sleep (ej: nanosleep).
 */
void platform_delay_ms(int ms);

// Canal direction (bridge)
/**
 * @brief Actualiza el sentido actual del canal para la capa plataforma.
 *
 * @details
 * La lógica del OS conoce el `canal_t`. La plataforma no.
 * Este puente permite que la plataforma (p.ej. ESP32) refleje el estado
 * del canal en hardware (ej: LED interno) sin acoplarse a estructuras del OS.
 *
 * @param direction Valor compatible con ship_direction_t o FLOW_DIR_NONE.
 */
void platform_set_canal_direction(int direction);

/**
 * @brief Lee el último sentido de canal publicado hacia la plataforma.
 */
int platform_get_canal_direction(void);

// Files
/**
 * @brief Lee un archivo de texto completo en un buffer.
 *
 * @details
 * Retorna la cantidad de bytes leidos (sin contar el terminador),
 * o un valor <= 0 en error. Si es posible, deja el buffer terminado en '\0'.
 */
int platform_read_text_file(const char* path, char* out, int out_len);

/**
 * @brief Monta el filesystem de configuración (ESP32: LittleFS).
 *
 * @details Llamar una vez al inicio (p. ej. en setup()) antes de app_init().
 * En SIM es no-op.
 */
void platform_filesystem_init(void);

// LEDs / PWM
/**
 * @brief Inicializa el subsistema PWM para LEDs.
 */
void platform_leds_init(void);

/**
 * @brief Ajusta el PWM de un LED por indice.
 * @param index LED index (0..N-1 segun la plataforma).
 * @param duty_0_255 PWM duty en rango 0..255.
 */
void platform_leds_set(int index, int duty_0_255);

// OLED / I2C display
/**
 * @brief Inicializa la pantalla OLED.
 */
void platform_oled_init(void);

/**
 * @brief Inicia un frame de dibujo (limpia el buffer).
 */
void platform_oled_begin_frame(void);

/**
 * @brief Dibuja un bitmap monocromatico.
 * @param x Posicion X en pixeles.
 * @param y Posicion Y en pixeles.
 * @param w Ancho del bitmap.
 * @param h Alto del bitmap.
 * @param bitmap Datos XBM (LSB first por byte).
 */
void platform_oled_draw_bitmap(int x, int y, int w, int h, const unsigned char* bitmap);

/**
 * @brief Dibuja una linea horizontal.
 * @param x Posicion X inicial.
 * @param y Posicion Y.
 * @param w Largo en pixeles.
 */
void platform_oled_draw_hline(int x, int y, int w);

/**
 * @brief Finaliza el frame y lo envia al display.
 */
void platform_oled_end_frame(void);



/**
 * @brief Señal visual de error crítico de configuración.
 *
 * ESP32:
 *   rojo x1
 *   naranja x3
 *   wait 1 segundo
 *   repeat forever
 *
 * SIM:
 *   imprime log y retorna.
 */

/**
 * @brief Señal visual de configuración cargada correctamente.
 *
 * ESP32:
 *   verde x1
 *   azul x3
 *   retorna para continuar ejecución normal.
 *
 * SIM:
 *   imprime log y retorna.
 */
void platform_signal_config_load_error(void);
void platform_signal_scheduler_error(void);
void platform_signal_config_success(void);

/**
 * @brief Prueba física inicial de salidas HW.
 *
 * ESP32:
 *   - prueba ambas tiras NeoPixel de cola
 *   - enciende LEDs uno por uno
 *   - enciende ambas tiras completas
 *   - apaga ambas tiras
 *
 * SIM:
 *   - imprime el patrón en consola.
 */
void platform_test_hw_init_output(void);


/**
 * @brief Dibuja texto simple en la pantalla OLED.
 *
 * @param line1 Primera línea.
 * @param line2 Segunda línea.
 * @param line3 Tercera línea.
 */
void platform_oled_show_boot_message(
    const char* line1,
    const char* line2,
    const char* line3
);

/**
 * @brief Escribe ambas colas LED como una operación atómica.
 *
 * @param right_values Valores de la tira derecha.
 * @param left_values Valores de la tira izquierda.
 * @param count Cantidad de LEDs por tira.
 *
 * Convención:
 *   0 = apagado
 *   1 = verde
 *   2 = amarillo
 *   3 = rojo
 *   4+ = blanco
 */
void platform_leds_write_queues(
    const int* right_values,
    const int* left_values,
    int count
);

void platform_oled_draw_text(
    int x,
    int y,
    const char* text
);

void platform_oled_draw_vline(
    int x,
    int y,
    int h
);

void platform_oled_draw_box(
    int x,
    int y,
    int w,
    int h
);

void platform_oled_draw_frame(
    int x,
    int y,
    int w,
    int h
);

/**
 * @brief Inicializa el módulo ultrasónico por hardware.
 *
 * ESP32:
 *   - configura TRIGGER como salida
 *   - configura ECHO como entrada con interrupción por flancos
 *   - crea una tarea de medición
 *   - aplica filtro de lecturas
 *   - notifica a app_on_ultrasonic_intrusion_changed(active)
 *
 * SIM:
 *   - no-op por ahora.
 */
void platform_ultrasonic_start(void);
void platform_ultrasonic_stop(void);


/**
 * @brief Inicia el modo runtime del LED interno.
 *
 * Después de los patrones de boot/error/success, el LED interno queda
 * encendido permanentemente según estado de canal o intrusión.
 */
void platform_status_led_start_runtime(void);

/**
 * @brief Actualiza el estado visual de intrusión del LED interno.
 *
 * active=1 -> blanco fijo.
 * active=0 -> vuelve al color según dirección del canal.
 */
void platform_status_led_set_intrusion_active(int active);

/**
 * @brief Actualiza el estado visual de dirección del canal del LED interno.
 *
 * LTR -> verde.
 * RTL -> rojo.
 * NONE/desconocido -> azul tenue.
 */
void platform_status_led_set_canal_direction(int direction);

/*
 * Serial bidireccional para UI externa.
 *
 * ESP32:
 *   usa Serial USB CDC.
 *
 * SIM:
 *   puede imprimir por stdout y, por ahora, no leer stdin.
 */
void platform_serialcomm_init(void);

int platform_serialcomm_write_line(
    const char* line
);

int platform_serialcomm_read_line(
    char* out,
    int out_len
);

/*
 * Falla fatal por colisión lógica/física del canal.
 *
 * Debe:
 *   - mostrar alerta en OLED
 *   - poner ambas tiras LED en rojo
 *   - detener el sistema en estado de error
 */
void platform_signal_collision_error(
    int ship_a_id,
    int ship_b_id,
    int position
);

void platform_leds_signal_collision_error(void);

void platform_oled_show_collision_error(void);

int app_request_shutdown(void);
int app_shutdown_requested(void);

#endif

