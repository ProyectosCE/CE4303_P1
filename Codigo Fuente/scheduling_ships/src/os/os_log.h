#ifndef OS_LOG_H
#define OS_LOG_H

// Logging del OS (capa C pura). Siempre debe usar platform_log internamente.
// Todo mensaje se espera en español.

void os_log(const char* msg);
void os_logf(const char* fmt, ...);

#endif
