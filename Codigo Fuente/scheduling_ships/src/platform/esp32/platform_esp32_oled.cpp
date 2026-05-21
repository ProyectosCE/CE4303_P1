/**
 * @file platform_esp32_oled.cpp
 * @brief Implementación de la capa OLED usando U8g2 para ESP32.
 *
 * Provee inicialización, dibujado básico y rutinas de ayuda para mostrar
 * mensajes de arranque y errores. Las funciones están expuestas mediante
 * enlace `extern "C"` para ser utilizadas desde código C del proyecto.
 */

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

extern "C" {
    #include "../interface.h"
}

#ifndef OLED_SDA_PIN
#define OLED_SDA_PIN -1
#endif

#ifndef OLED_SCL_PIN
#define OLED_SCL_PIN -1
#endif

/**
 * @brief Indicador de que el controlador OLED ya fue inicializado.
 */
static int g_oled_initialized = 0;

/**
 * @brief Instancia del controlador U8g2 usando interfaz HW I2C.
 *
 * Se utiliza la variante _F_ (full framebuffer) para facilitar operaciones
 * de dibujo sencillas desde la aplicación.
 */
static U8G2_SSD1306_128X64_NONAME_F_HW_I2C g_oled(
    U8G2_R0,
    U8X8_PIN_NONE
);

/**
 * @brief Inicializa la comunicación I2C y el controlador OLED.
 *
 * Si las macros `OLED_SDA_PIN` y `OLED_SCL_PIN` están definidas con pines
 * válidos, se inicializa `Wire` con esos pines; en caso contrario se usa la
 * inicialización por defecto de `Wire.begin()`.
 */
extern "C" void platform_oled_init(void) {
    if (g_oled_initialized) {
        return;
    }

    if (OLED_SDA_PIN >= 0 && OLED_SCL_PIN >= 0) {
        Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);
    } else {
        Wire.begin();
    }

    g_oled.begin();
    g_oled.setDrawColor(1);

    g_oled_initialized = 1;

    platform_log("OLED: initialized");
}

/**
 * @brief Prepara el buffer interno para comenzar a dibujar un nuevo frame.
 */
extern "C" void platform_oled_begin_frame(void) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.clearBuffer();
}

/**
 * @brief Dibuja un bitmap XBM en el buffer del OLED.
 *
 * @param x Coordenada X de destino.
 * @param y Coordenada Y de destino.
 * @param w Ancho del bitmap.
 * @param h Alto del bitmap.
 * @param bitmap Puntero a los datos XBM.
 */
extern "C" void platform_oled_draw_bitmap(
    int x,
    int y,
    int w,
    int h,
    const unsigned char* bitmap
) {
    if (bitmap == 0) {
        return;
    }

    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.drawXBMP(x, y, w, h, bitmap);
}

/**
 * @brief Dibuja una línea horizontal en el buffer del OLED.
 */
extern "C" void platform_oled_draw_hline(
    int x,
    int y,
    int w
) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.drawHLine(x, y, w);
}

/**
 * @brief Envía el buffer actual al display físico para mostrar el frame.
 */
extern "C" void platform_oled_end_frame(void) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.sendBuffer();
}

/**
 * @brief Muestra un mensaje de arranque en tres líneas en la pantalla OLED.
 *
 * Se selecciona una fuente legible para el boot y se escribe cada línea en
 * posiciones verticales fijas antes de enviar el buffer.
 */
extern "C" void platform_oled_show_boot_message(
    const char* line1,
    const char* line2,
    const char* line3
) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.clearBuffer();

    g_oled.setFont(u8g2_font_6x12_tf);

    g_oled.drawStr(0, 14, line1 != 0 ? line1 : "");
    g_oled.drawStr(0, 32, line2 != 0 ? line2 : "");
    g_oled.drawStr(0, 50, line3 != 0 ? line3 : "");

    g_oled.sendBuffer();
}

/**
 * @brief Dibuja texto libre en la posición indicada usando fuente pequeña.
 */
extern "C" void platform_oled_draw_text(
    int x,
    int y,
    const char* text
) {
    if (text == 0) return;

    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.setFont(u8g2_font_5x8_tf);
    g_oled.drawStr(x, y, text);
}

/**
 * @brief Dibuja una línea vertical en el buffer del OLED.
 */
extern "C" void platform_oled_draw_vline(
    int x,
    int y,
    int h
) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.drawVLine(x, y, h);
}

/**
 * @brief Dibuja un rectángulo sólido en el buffer del OLED.
 */
extern "C" void platform_oled_draw_box(
    int x,
    int y,
    int w,
    int h
) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.drawBox(x, y, w, h);
}

/**
 * @brief Dibuja un marco (rectángulo vacío) en el buffer del OLED.
 */
extern "C" void platform_oled_draw_frame(
    int x,
    int y,
    int w,
    int h
) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.drawFrame(x, y, w, h);
}

/**
 * @brief Muestra en el OLED el mensaje de colisión fatal con texto y línea.
 */
extern "C" void platform_oled_show_collision_error(void) {
    platform_oled_init();

    platform_oled_begin_frame();

    platform_oled_draw_text(0, 10, "EL sistema fallo");
    platform_oled_draw_text(0, 24, "dos barcos");
    platform_oled_draw_text(0, 38, "colisionaron");

    platform_oled_draw_hline(0, 48, 127);

    platform_oled_draw_text(0, 62, "ERROR FATAL");

    platform_oled_end_frame();
}