#include "os/ship.h"
#include "os/os_log.h"
#include "os/ship_thread.h"



// NUEVAS IMPORTACIONES
#include <ul_thread_backend.h>
#include <ul_thread.h>

#if defined(ARDUINO)
#include "os/ship_thread.h"
#include "os/canal.h"
#include "os/os_sync.h"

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
    // thread.remaining_time representa "distancia restante" (posiciones) dentro del canal.
    // La velocidad (speed) representa cuántas posiciones puede avanzar por tick.
    s.remaining_time = (canal_length > 0) ? canal_length : 1;

    s.state = STATE_WAITING;

    return s;
}




ship_thread_t ship_thread_create(
    const ship_t* ship,
    int arrival_time_ticks,
    int deadline_ticks
) {
    ship_thread_t st;

    ul_thread_init(
        &st.thread,
        ship->id,
        ship->priority,
        ship->remaining_time
    );

    st.ship = *ship;

    st.thread.remaining_time = ship->remaining_time;
    st.thread.state = UL_THREAD_WAITING;
    st.ship.state = STATE_WAITING;

    st.thread.arrival_time = arrival_time_ticks;
    st.thread.deadline = deadline_ticks;

    st.thread.wcet_ticks = ship->remaining_time;
    st.thread.period_ticks = deadline_ticks;
    st.thread.abs_deadline = 0;

    st.thread.quantum = 0;

    st.canal_pos = -1;
    st.canal_ctx = 0;

    st.last_move_result = 0;
    st.blocked_by_id = -1;

    st.thread.entry = 0;
    st.thread.arg = 0;
    st.thread.user_data = (void*)&st;
    st.thread.backend_handle = 0;

#if defined(ARDUINO)
    st.task_handle = 0;
    st.core_id = 1;
#endif

    return st;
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
    ship_thread_t* pcb = (ship_thread_t*)arg;

    // Punto 1 del refactor: cada barco existe como vTask.
    // Por ahora, la tarea queda bloqueada hasta que el "calendarizador" la despierte
    // (punto 3: wake/sleep). La lógica de avance se implementa después (punto 4).
    for (;;) {
        (void)pcb;
        ul_thread_backend_sleep_until_wake();

        // Lee estado/canal bajo el semáforo de estados.
        os_sync_lock();
        ship_state_t st = pcb->thread.state;
        canal_t* canal = (canal_t*)pcb->canal_ctx;
        os_sync_unlock();

        // Si por cualquier razón la tarea fue notificada pero no está RUNNING,
        // no ejecuta trabajo y vuelve a dormir.
        if (st != UL_THREAD_RUNNING || canal == 0) {
            continue;
        }

        // Punto 4 del refactor (especificación):
        // - Cada wake avanza exactamente 1 posición (si es posible).
        // - El control de velocidad se logra despertando más/menos veces por tick.
        int r = canal_avanzar_una_pos(canal, pcb);
        int blocker = -1;
        if (r == 0) {
            blocker = canal_blocker_id(canal, pcb);
        }

        int prev_r = 0;
        int prev_blocker = -1;

        // Actualiza matriz de estados bajo mutex global.
        os_sync_lock();
        prev_r = pcb->last_move_result;
        prev_blocker = pcb->blocked_by_id;
        pcb->last_move_result = r;
        pcb->blocked_by_id = blocker;
        if (r == 1) {
            if (pcb->thread.remaining_time > 0) {
                pcb->thread.remaining_time--;
            }
        } else if (r == 2) {
            pcb->thread.remaining_time = 0;
        }
        os_sync_unlock();

        // Log explícito de bloqueo (punto 5/6): barco rápido alcanzó a uno lento.
        // Se evita spamear: solo se loggea si cambió el estado de bloqueo.
        if (r == 0 && (prev_r != 0 || prev_blocker != blocker)) {
            if (blocker >= 0) {
                os_logf("SHIP: barco %d bloqueado por %d", pcb->ship.id, blocker);
            } else {
                os_logf("SHIP: barco %d bloqueado (sin blocker identificado)", pcb->ship.id);
            }
        } else if (r == 1 && prev_r == 0) {
            os_logf("SHIP: barco %d desbloqueado", pcb->ship.id);
        }
    }
#else
    (void)arg;
#endif
}
