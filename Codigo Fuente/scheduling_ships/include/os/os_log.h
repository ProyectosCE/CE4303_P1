#ifndef OS_LOG_H
#define OS_LOG_H

typedef enum {
    OS_LOG_LEVEL_INFO = 0,
    OS_LOG_LEVEL_WARN,
    OS_LOG_LEVEL_ERROR
} os_log_level_t;

void os_log_set_enabled(int enabled);

void os_log_info(const char* fmt, ...);
void os_log_warn(const char* fmt, ...);
void os_log_error(const char* fmt, ...);

void os_log_tick_event(
    int tick,
    const char* event,
    const char* fmt,
    ...
);

#endif