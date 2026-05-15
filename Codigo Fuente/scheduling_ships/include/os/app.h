#ifndef APP_H
#define APP_H

/**
 * @file app.h
 * @brief API del "núcleo" de la aplicación OS.
 *
 * @details
 * `app_init()` inicializa todo el sistema (configuración, scheduler, canal).
 * `app_loop()` ejecuta 1 iteración (1 tick) de la simulación.
 */

void app_init(void);
void app_loop(void);

int app_is_done(void);

#endif