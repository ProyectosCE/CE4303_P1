
/**
 * @file leds_cola.h
 * @brief Control y gestión de los LEDs de la cola de barcos.
 *
 * Proporciona las definiciones, estructuras y funciones para inicializar,
 * configurar y publicar el estado de los LEDs de la cola, utilizados para
 * indicar información relevante en el sistema de simulación de barcos.
 *
 * @author Autor del sistema
 * @date 2026-05-15
 */

#ifndef IO_LEDS_COLA_H
#define IO_LEDS_COLA_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @def LEDS_COLA_MAX_POS
 * @brief Número máximo de posiciones de LEDs en la cola.
 */
#ifndef LEDS_COLA_MAX_POS
#define LEDS_COLA_MAX_POS 4
#endif

/**
 * @def LEDS_COLA_TASK_STACK_BYTES
 * @brief Tamaño de stack en bytes para la tarea de LEDs de la cola.
 */
#ifndef LEDS_COLA_TASK_STACK_BYTES
#define LEDS_COLA_TASK_STACK_BYTES 4096
#endif

/**
 * @enum leds_cola_side_t
 * @brief Lados posibles para los LEDs de la cola.
 */
typedef enum {
    LEDS_COLA_LEFT = 0,   /**< Lado izquierdo de la cola. */
    LEDS_COLA_RIGHT = 1   /**< Lado derecho de la cola. */
} leds_cola_side_t;

/**
 * @struct leds_cola_snapshot_t
 * @brief Estructura que almacena el estado PWM de los LEDs de la cola.
 *
 * El arreglo pwm almacena el valor de modulación por ancho de pulso para cada LED.
 */
typedef struct {
    int pwm[LEDS_COLA_MAX_POS]; /**< Valores PWM para cada posición de LED. */
} leds_cola_snapshot_t;

/**
 * @struct leds_cola_task_config_t
 * @brief Configuración para la tarea de manejo de LEDs de la cola.
 *
 * Define el núcleo y la prioridad con la que se ejecutará la tarea.
 */
typedef struct {
    int core_id;   /**< Núcleo donde se ejecutará la tarea. */
    int priority;  /**< Prioridad de la tarea. */
} leds_cola_task_config_t;

/**
 * @brief Inicializa el sistema de LEDs de la cola.
 *
 * Debe llamarse antes de cualquier otra función de este módulo.
 */
void leds_cola_init(void);

/**
 * @brief Inicia las tareas asociadas al manejo de los LEDs de la cola.
 *
 * @param config Puntero a la configuración de la tarea (núcleo y prioridad).
 */
void leds_cola_start_tasks(
    const leds_cola_task_config_t* config
);

/**
 * @brief Publica el estado de los LEDs de la cola para ambos lados.
 *
 * Esta función actualiza los valores PWM de los LEDs de la cola izquierda y derecha.
 *
 * @param left  Puntero al snapshot de LEDs del lado izquierdo.
 * @param right Puntero al snapshot de LEDs del lado derecho.
 */
void leds_cola_publish_snapshots(
    const leds_cola_snapshot_t* left,
    const leds_cola_snapshot_t* right
);

#ifdef __cplusplus
}
#endif

#endif