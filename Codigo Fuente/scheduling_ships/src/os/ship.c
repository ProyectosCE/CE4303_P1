#include "ship.h"
#include "os_log.h"

#if defined(ARDUINO)
#include "pcb.h"
#include "canal.h"
#include "os_sync.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

/**
 * @file ship.c
 * @brief Implementación de creación e impresión de barcos.
 */

// Crear barco
ship_t ship_create(int id, ship_direction_t dir, int priority, int speed, int canal_length) {
    ship_t s;

    s.id = id;
    s.direction = dir;
    s.priority = priority;
    s.speed = speed;

    // Punto 4 del refactor: modelamos el avance por posiciones.
    // remaining_time representa "distancia restante" (posiciones) dentro del canal.
    // La velocidad (speed) representa cuántas posiciones puede avanzar por tick.
    s.remaining_time = (canal_length > 0) ? canal_length : 1;

    s.state = STATE_WAITING;

    return s;
}

// Convertir enums a texto
static const char* direction_to_str(ship_direction_t dir) {
    return (dir == DIR_LEFT) ? "IZQUIERDA" : "DERECHA";
}

static const char* state_to_str(ship_state_t state) {
    switch (state) {
        case STATE_WAITING: return "NUEVO";
        case STATE_READY: return "LISTO";
        case STATE_RUNNING: return "EJECUTANDO";
        case STATE_DONE: return "TERMINADO";
        default: return "DESCONOCIDO";
    }
}

// Imprimir barco
void ship_print(const ship_t* ship) {
    os_logf(
        "BARCO: %d | Dir: %s | Prio: %d | Vel: %d | Tiempo: %d | Estado: %s",
        ship->id,
        direction_to_str(ship->direction),
        ship->priority,
        ship->speed,
        ship->remaining_time,
        state_to_str(ship->state)
    );
}

// SHIP TASK
// Esta función se llama desde el scheduler para simular el paso del tiempo en un barco.
// Cada barco tiene su propia tarea (vtask) que se encarga de avanzar su posición en el canal y actualizar su estado. El scheduler se encarga de despertar a la tarea del barco correspondiente en cada tick, y la tarea del barco se encarga de avanzar su posición y luego dormirse nuevamente hasta el siguiente tick. De esta forma, cada barco se ejecuta de forma autónoma, pero el scheduler controla cuándo cada barco se despierta para avanzar.
void ship_task(void* arg) {
#if defined(ARDUINO)
    pcb_t* pcb = (pcb_t*)arg;

    // Punto 1 del refactor: cada barco existe como vTask.
    // Por ahora, la tarea queda bloqueada hasta que el "calendarizador" la despierte
    // (punto 3: wake/sleep). La lógica de avance se implementa después (punto 4).
    for (;;) {
        (void)pcb;
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        // Si por cualquier razón la tarea fue notificada pero no está RUNNING,
        // no ejecuta trabajo y vuelve a dormir.
        if (pcb->state != STATE_RUNNING) {
            continue;
        }

        canal_t* canal = (canal_t*)pcb->canal_ctx;
        if (canal == 0) {
            continue;
        }

        int steps = (pcb->ship.speed > 0) ? pcb->ship.speed : 1;

        os_sync_lock();
        for (int i = 0; i < steps; i++) {
            int r = canal_step_ship(canal, pcb);
            if (r == 1) {
                if (pcb->remaining_time > 0) {
                    pcb->remaining_time--;
                }
            } else if (r == 2) {
                pcb->remaining_time = 0;
                break;
            } else {
                // Bloqueado (celda siguiente ocupada): por ahora no avanza.
                break;
            }
        }
        os_sync_unlock();

        // Placeholder: cuando se implemente wake/sleep + avance,
        // aquí se ejecutará 1 "paso" del barco y volverá a bloquearse.
    }
#else
    (void)arg;
#endif
}
