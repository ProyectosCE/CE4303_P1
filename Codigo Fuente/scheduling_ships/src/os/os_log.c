#include "os/os_log.h"

#include <stdarg.h>
#include <stdio.h>

static int g_os_log_enabled = 1;

void os_log_set_enabled(int enabled) {
    g_os_log_enabled = enabled;
}

static void os_log_vprint(
    const char* level,
    const char* fmt,
    va_list args
) {
    if (!g_os_log_enabled) return;

    printf("[%s] ", level);
    vprintf(fmt, args);
    printf("\n");
}

void os_log_info(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    os_log_vprint("INFO", fmt, args);
    va_end(args);
}

void os_log_warn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    os_log_vprint("WARN", fmt, args);
    va_end(args);
}

void os_log_error(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    os_log_vprint("ERROR", fmt, args);
    va_end(args);
}

void os_log_tick_event(
    int tick,
    const char* event,
    const char* fmt,
    ...
) {
    if (!g_os_log_enabled) return;

    printf("[tick=%d] %s ", tick, event);

    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);

    printf("\n");
}