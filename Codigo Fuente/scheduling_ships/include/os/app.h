
/**
 * @file app.h
 * @brief API del "núcleo" de la aplicación OS.
 *
 * Proporciona las funciones principales para inicializar y ejecutar la simulación del sistema operativo de barcos.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef APP_H
#define APP_H

/**
 * @brief Inicializa todo el sistema (configuración, scheduler, canal, etc).
 *
 * Debe llamarse antes de app_loop().
 */
void app_init(void);

/**
 * @brief Ejecuta una iteración (tick) de la simulación.
 *
 * Debe llamarse en un bucle hasta que app_is_done() retorne verdadero.
 */
void app_loop(void);

/**
 * @brief Indica si la simulación ha finalizado.
 *
 * @return 1 si la simulación terminó, 0 en caso contrario.
 */
int app_is_done(void);

#endif