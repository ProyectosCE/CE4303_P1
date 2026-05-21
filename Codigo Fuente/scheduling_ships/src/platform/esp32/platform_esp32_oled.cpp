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

static int g_oled_initialized = 0;

static U8G2_SSD1306_128X64_NONAME_F_HW_I2C g_oled(
    U8G2_R0,
    U8X8_PIN_NONE
);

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

extern "C" void platform_oled_begin_frame(void) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.clearBuffer();
}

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

extern "C" void platform_oled_end_frame(void) {
    if (!g_oled_initialized) {
        platform_oled_init();
    }

    g_oled.sendBuffer();
}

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