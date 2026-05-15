#include "io/oled_canal.h"

#include "../platform/interface.h"


#include "os/os_log.h"
#include <ul_thread_backend.h>

#if defined(ARDUINO)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#endif

/**
 * @file oled_canal.c
 * @brief Visualizacion del canal en pantalla OLED (128x64).
 *
 * @details
 * Este módulo convierte el estado lógico del canal (barcos activos + posición)
 * en una representación compacta para un display 128x64.
 *
 * Conceptos:
 * - Cada barco se dibuja como un bitmap 8x12 dependiente de su prioridad y
 *   dirección.
 * - La posición lógica (`canal_pos`) se proyecta a coordenadas X en pantalla.
 * - Se evita traslape mediante un layout “front-to-back” que oculta barcos
 *   cuando el canal está muy congestionado para el ancho disponible.
 *
 * Concurrencia:
 * - En ESP32 las publicaciones/lecturas del snapshot se protegen con mutex.
 * - El render corre en una tarea ULT que se despierta únicamente cuando hay
 *   cambios (publish) para evitar refrescos innecesarios.
 */

#define OLED_CANAL_MARGIN_X 2
#define OLED_CANAL_LINE_Y (OLED_CANAL_HEIGHT / 2)
#define OLED_CANAL_TOP_Y 16
#define OLED_CANAL_BOTTOM_Y 48

#define OLED_SYMBOL_W 8
#define OLED_SYMBOL_H 12
#define OLED_SYMBOL_GAP_X 1

static int oled_inited = 0;
static int cached_canal_length = 100;

static oled_canal_snapshot_list_t g_oled_snapshot_list;
static int g_oled_canal_len = 100;

static ul_thread_t g_oled_thread;
static int g_oled_thread_created = 0;


typedef struct {
    const oled_ship_snapshot_t* ship;
    const unsigned char* symbol;

    int raw_x;
    int x;
    int y;

    int visible;
} oled_draw_item_t;

#if defined(ARDUINO)
static TaskHandle_t g_oled_task_handle = 0;
static StaticTask_t g_oled_task_tcb;

#define OLED_CANAL_TASK_STACK_WORDS \
    ((OLED_CANAL_TASK_STACK_BYTES + sizeof(StackType_t) - 1) / sizeof(StackType_t))

static StackType_t g_oled_task_stack[OLED_CANAL_TASK_STACK_WORDS];

static SemaphoreHandle_t g_oled_mutex = 0;
#endif

/*
 * Símbolos 8x12.
 *
 * Prioridad 1:
 *   barca pequeña, lenta.
 *
 * Prioridad 2:
 *   barco pesquero, más grande y sólido.
 *
 * Prioridad 3:
 *   patrulla, forma rápida y agresiva.
 *
 * Nota:
 * Las máscaras están corregidas para que:
 *   *_right apunte hacia la derecha
 *   *_left  apunte hacia la izquierda
 */

/* Prioridad 1: barca pequeña */

static const unsigned char k_symbol_low_right[12] = {
    0x00,
    0x00,
    0x00,
    0x10,
    0x18,
    0x3C,
    0x7E,
    0x7C,
    0x38,
    0x10,
    0x00,
    0x00
};

static const unsigned char k_symbol_low_left[12] = {
    0x00,
    0x00,
    0x00,
    0x08,
    0x18,
    0x3C,
    0x7E,
    0x3E,
    0x1C,
    0x08,
    0x00,
    0x00
};

/* Prioridad 2: pesquero */

static const unsigned char k_symbol_mid_right[12] = {
    0x00,
    0x08,
    0x1C,
    0x1E,
    0x7E,
    0xFF,
    0xFF,
    0x7E,
    0x3C,
    0x18,
    0x00,
    0x00
};

static const unsigned char k_symbol_mid_left[12] = {
    0x00,
    0x10,
    0x38,
    0x78,
    0x7E,
    0xFF,
    0xFF,
    0x7E,
    0x3C,
    0x18,
    0x00,
    0x00
};

/* Prioridad 3: patrulla rápida */

static const unsigned char k_symbol_high_right[12] = {
    0x00,
    0x04,
    0x0C,
    0x1C,
    0x3E,
    0x7F,
    0xFF,
    0x7F,
    0x3E,
    0x1C,
    0x0C,
    0x04
};

static const unsigned char k_symbol_high_left[12] = {
    0x00,
    0x20,
    0x30,
    0x38,
    0x7C,
    0xFE,
    0xFF,
    0xFE,
    0x7C,
    0x38,
    0x30,
    0x20
};

static int clamp_int(int v, int lo, int hi) {
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

/*
 * Prototipos internos.
 * Necesarios porque oled_canal_update_snapshot_list()
 * usa estas funciones antes de que estén definidas.
 */


 static void oled_sort_draw_items_front_to_back(
    oled_draw_item_t* items,
    int count,
    int direction
);

static void oled_apply_no_overlap_layout(
    oled_draw_item_t* items,
    int count,
    int direction
);


static int priority_bucket(int prio);

static const unsigned char* select_symbol(
    const oled_ship_snapshot_t* pcb
);

static int oled_ship_x_from_pos(
    const oled_ship_snapshot_t* ship,
    int canal_length
);

static int oled_ship_y_for_lane(
    int index
);

static void oled_draw_speed_trail(
    const oled_ship_snapshot_t* ship,
    int x,
    int y
);

static void snapshot_from_ship_thread(
    const ship_thread_t* src,
    oled_ship_snapshot_t* dst
);



static int oled_snapshot_equal(
    const oled_ship_snapshot_t* a,
    const oled_ship_snapshot_t* b
) {
    if (a == 0 || b == 0) return 0;

    return a->id == b->id &&
           a->direction == b->direction &&
           a->priority == b->priority &&
           a->speed == b->speed &&
           a->canal_pos == b->canal_pos &&
           a->total_time == b->total_time &&
           a->remaining_time == b->remaining_time &&
           a->quantum == b->quantum &&
           a->ship_state == b->ship_state &&
           a->thread_state == b->thread_state;
}



static int oled_snapshot_list_equal(
    const oled_canal_snapshot_list_t* a,
    const oled_canal_snapshot_list_t* b
) {
    if (a == 0 || b == 0) return 0;

    if (a->count != b->count) {
        return 0;
    }

    for (int i = 0; i < a->count; i++) {
        if (!oled_snapshot_equal(&a->ships[i], &b->ships[i])) {
            return 0;
        }
    }

    return 1;
}


/**
 * @brief Renderiza un snapshot completo del canal.
 *
 * @details
 * Esta función es el “render” principal: dibuja el canal (líneas) y luego los
 * barcos. Para que la lectura sea estable, se copia el contenido recibido a un
 * arreglo de items de dibujo, se ordena (barco “de adelante” primero) y se
 * aplica un layout sin traslape.
 *
 * @param canal_length Longitud lógica del canal (posiciones). Si es <=0 se usa
 *                     el valor cacheado.
 * @param list Lista de barcos a dibujar (hasta `OLED_CANAL_MAX_SHIPS`).
 */

void oled_canal_update_snapshot_list(
    int canal_length,
    const oled_canal_snapshot_list_t* list
) {
    if (!oled_inited) {
        int len = (canal_length > 0)
            ? canal_length
            : cached_canal_length;

        oled_canal_init(len);
    }

    int len = (canal_length > 0)
        ? canal_length
        : cached_canal_length;

    platform_oled_begin_frame();

    /*
     * Dibujar ancho físico del canal.
     */
    int line_w = OLED_CANAL_WIDTH - (OLED_CANAL_MARGIN_X * 2);

    if (line_w > 0) {
        platform_oled_draw_hline(
            OLED_CANAL_MARGIN_X,
            OLED_CANAL_TOP_Y,
            line_w
        );

        platform_oled_draw_hline(
            OLED_CANAL_MARGIN_X,
            OLED_CANAL_BOTTOM_Y,
            line_w
        );
    }

    if (list != 0) {
    int count = list->count;

    if (count < 0) {
        count = 0;
    }

    if (count > OLED_CANAL_MAX_SHIPS) {
        count = OLED_CANAL_MAX_SHIPS;
    }

    oled_draw_item_t items[OLED_CANAL_MAX_SHIPS];
    int item_count = 0;
    int direction = FLOW_DIR_NONE;

    for (int i = 0; i < count; i++) {
        const oled_ship_snapshot_t* ship = &list->ships[i];

        if (ship->canal_pos < 0) {
            continue;
        }

        const unsigned char* symbol = select_symbol(ship);

        if (symbol == 0) {
            continue;
        }

        if (direction == FLOW_DIR_NONE) {
            direction = ship->direction;
        }

        items[item_count].ship = ship;
        items[item_count].symbol = symbol;
        items[item_count].raw_x = oled_ship_x_from_pos(ship, len);
        items[item_count].x = items[item_count].raw_x;
        items[item_count].y = oled_ship_y_for_lane(0);
        items[item_count].visible = 1;

        item_count++;

        if (item_count >= OLED_CANAL_MAX_SHIPS) {
            break;
        }
    }

    oled_sort_draw_items_front_to_back(
        items,
        item_count,
        direction
    );

    oled_apply_no_overlap_layout(
        items,
        item_count,
        direction
    );

    /*
     * Primero se dibujan estelas.
     * Un barco puede quedar sobre la estela de otro sin problema.
     */
    for (int i = 0; i < item_count; i++) {
        if (!items[i].visible) {
            continue;
        }

        oled_draw_speed_trail(
            items[i].ship,
            items[i].x,
            items[i].y
        );
    }

    /*
     * Luego se dibujan los barcos.
     * Así ningún cuerpo de barco se monta sobre otro.
     */
    for (int i = 0; i < item_count; i++) {
        if (!items[i].visible) {
            continue;
        }

        platform_oled_draw_bitmap(
            items[i].x,
            items[i].y,
            OLED_SYMBOL_W,
            OLED_SYMBOL_H,
            items[i].symbol
        );
    }
}

    platform_oled_end_frame();
}



/**
 * @brief **[HILO OLED]** Tarea que renderiza cuando `oled_canal_publish_*` la despierta.
 */
static void oled_canal_task(void* arg) {
    (void)arg;

    oled_canal_snapshot_list_t local;
    int len_local = 100;

    for (;;) {
        ul_thread_backend_sleep_until_wake();

        if (ul_thread_backend_should_stop()) {
            break;
        }

#if defined(ARDUINO)
        if (g_oled_mutex != 0) {
            xSemaphoreTake(g_oled_mutex, portMAX_DELAY);
        }
#endif

        len_local = g_oled_canal_len;
        local = g_oled_snapshot_list;

#if defined(ARDUINO)
        if (g_oled_mutex != 0) {
            xSemaphoreGive(g_oled_mutex);
        }
#endif

        oled_canal_update_snapshot_list(
            len_local,
            &local
        );
    }
}

/**
 * @brief Inicia la tarea de render de OLED (si no existe).
 *
 * @details
 * La tarea duerme hasta que:
 * - Se publica un snapshot nuevo (cambia canal_len o lista), o
 * - Se fuerza un wake de arranque para dibujar el primer frame.
 *
 * @param config Config opcional (core/priority). Si es `NULL` se usan defaults.
 */

void oled_canal_start_task(
    const oled_canal_task_config_t* config
) {
    oled_canal_init(cached_canal_length);

#if defined(ARDUINO)
    if (g_oled_mutex == 0) {
        g_oled_mutex = xSemaphoreCreateMutex();
    }
#endif

    if (g_oled_thread_created) {
        return;
    }

    int core_id = 1;
    int priority = 1;

    if (config != 0) {
        core_id = config->core_id;
        priority = config->priority;
    }

    if (core_id < 0) {
        core_id = 1;
    }

    if (priority <= 0) {
        priority = 1;
    }

#if defined(ARDUINO)
    void* stack_buffer = g_oled_task_stack;
    void* task_buffer = &g_oled_task_tcb;
#else
    void* stack_buffer = 0;
    void* task_buffer = 0;
#endif

    ul_thread_init(&g_oled_thread, 2001, priority, 0);
    g_oled_thread.entry = oled_canal_task;
    g_oled_thread.arg = 0;

    /* [CREACIÓN DE HILO] vTask estática para refresco de pantalla. */
    g_oled_thread_created = ul_thread_backend_create_static_pinned(
        &g_oled_thread,
        "oled",
        OLED_CANAL_TASK_STACK_BYTES,
        priority,
        core_id,
        stack_buffer,
        task_buffer
    );

    if (!g_oled_thread_created) {
        os_log("OLED: no se pudo crear task");
        return;
    }

#if defined(ARDUINO)
    /*
     * Primer frame: la task solo despierta si publish detecta cambio;
     * al arranque snapshot y canal_len ya coinciden con el estado vacío.
     */
    oled_canal_snapshot_list_t boot_list;
    boot_list.count = 0;
    oled_canal_update_snapshot_list(cached_canal_length, &boot_list);
    ul_thread_backend_wake(&g_oled_thread);
#endif
}

/**
 * @brief Publica un solo barco como lista de tamaño 1 (conveniencia).
 */
void oled_canal_publish_snapshot(
    int canal_len,
    const oled_ship_snapshot_t* ship
) {
    oled_canal_snapshot_list_t list;

    list.count = 0;

    if (ship != 0) {
        list.count = 1;
        list.ships[0] = *ship;
    }

    oled_canal_publish_snapshot_list(
        canal_len,
        &list
    );
}

/**
 * @brief Publica lista de barcos y despierta tarea OLED si hubo cambio.
 *
 * @details En ESP32 copia bajo `g_oled_mutex` antes de notificar a `oled_canal_task`.
 */
void oled_canal_publish_snapshot_list(
    int canal_len,
    const oled_canal_snapshot_list_t* list
) {
    int notify = 0;
    oled_canal_snapshot_list_t safe_list;

    safe_list.count = 0;

    if (list != 0) {
        safe_list = *list;

        if (safe_list.count < 0) {
            safe_list.count = 0;
        }

        if (safe_list.count > OLED_CANAL_MAX_SHIPS) {
            safe_list.count = OLED_CANAL_MAX_SHIPS;
        }
    }

#if defined(ARDUINO)
    if (g_oled_mutex != 0) {
        xSemaphoreTake(g_oled_mutex, portMAX_DELAY);
    }
#endif

    if (g_oled_canal_len != canal_len) {
        notify = 1;
    }

    if (!oled_snapshot_list_equal(&g_oled_snapshot_list, &safe_list)) {
        notify = 1;
    }

    g_oled_canal_len = canal_len;
    g_oled_snapshot_list = safe_list;

#if defined(ARDUINO)
    if (g_oled_mutex != 0) {
        xSemaphoreGive(g_oled_mutex);
    }
#endif

    if (notify && g_oled_thread_created) {
        ul_thread_backend_wake(&g_oled_thread);
    }
}



static int priority_bucket(int prio) {
	if (prio <= OLED_PRIO_LOW_MAX) return 0;
	if (prio <= OLED_PRIO_MED_MAX) return 1;
	return 2;
}

static void snapshot_from_ship_thread(
    const ship_thread_t* src,
    oled_ship_snapshot_t* dst
) {
    if (src == 0 || dst == 0) return;

    dst->id = src->ship.id;
    dst->direction = src->ship.direction;
    dst->priority = src->ship.priority;
    dst->speed = src->ship.speed;

    dst->canal_pos = src->canal_pos;

    dst->total_time = src->ship.remaining_time;
    dst->remaining_time = src->thread.remaining_time;
    dst->quantum = src->thread.quantum;

    dst->ship_state = src->ship.state;
    dst->thread_state = src->thread.state;
}

static int total_ticks_for_pcb(const oled_ship_snapshot_t* pcb) {
    if (pcb == 0) return 1;

    int total = pcb->total_time;

    if (total <= 0 && cached_canal_length > 0) {
        int speed = (pcb->speed > 0) ? pcb->speed : 1;
        total = cached_canal_length / speed;
    }

    if (total <= 0) total = 1;
    return total;
}

static const unsigned char* select_symbol(
    const oled_ship_snapshot_t* pcb
) {
    if (pcb == 0) return 0;

    int is_left_to_right =
        (pcb->direction == DIR_LEFT_TO_RIGHT);

    int bucket = priority_bucket(pcb->priority);

    if (is_left_to_right) {
        if (bucket == 0) return k_symbol_low_right;
        if (bucket == 1) return k_symbol_mid_right;
        return k_symbol_high_right;
    }

    if (bucket == 0) return k_symbol_low_left;
    if (bucket == 1) return k_symbol_mid_left;
    return k_symbol_high_left;
}

/** @brief Inicializa backend OLED y longitud cacheada del canal. */
void oled_canal_init(int canal_length) {
	cached_canal_length = (canal_length > 0) ? canal_length : 100;

	platform_oled_init();
	oled_inited = 1;
}

/**
 * @brief Limpia el display (frame vacío) de forma inmediata.
 */

void oled_canal_clear(void) {
	if (!oled_inited) {
		platform_oled_init();
		oled_inited = 1;
	}
	platform_oled_begin_frame();
	platform_oled_end_frame();
}

/**
 * @brief Actualiza el display a partir del estado vivo del `canal_t`.
 *
 * @details
 * Itera por los activos del canal, convierte cada `ship_thread_t` a
 * `oled_ship_snapshot_t` y manda el snapshot al renderer.
 *
 * @param canal Puntero al canal (puede ser `NULL`, dibuja vacío con len cacheado).
 */

void oled_canal_update(
    const canal_t* canal
) {
    int len = (canal != 0)
        ? canal->length
        : cached_canal_length;

    oled_canal_snapshot_list_t list;
    list.count = 0;

    if (canal != 0) {
        int n = canal_active_count(canal);

        if (n > OLED_CANAL_MAX_SHIPS) {
            n = OLED_CANAL_MAX_SHIPS;
        }

        for (int i = 0; i < n; i++) {
            ship_thread_t* pcb = canal_active_at(canal, i);

            if (pcb == 0) continue;
            if (pcb->canal_pos < 0) continue;

            snapshot_from_ship_thread(
                pcb,
                &list.ships[list.count]
            );

            list.count++;
        }
    }

    oled_canal_update_snapshot_list(
        len,
        &list
    );
}

/**
 * @brief Obtiene el último snapshot publicado (para telemetría/diagnóstico).
 *
 * @param canal_len_out Salida: longitud lógica del canal.
 * @param list_out Salida: lista de barcos.
 * @return `0` si ok, `-1` si argumentos inválidos.
 */

int oled_canal_get_last_snapshot_list(
    int* canal_len_out,
    oled_canal_snapshot_list_t* list_out
) {
    if (canal_len_out == 0 || list_out == 0) {
        return -1;
    }

#if defined(ARDUINO)
    if (g_oled_mutex != 0) {
        xSemaphoreTake(g_oled_mutex, portMAX_DELAY);
    }
#endif

    *canal_len_out = g_oled_canal_len;
    *list_out = g_oled_snapshot_list;

#if defined(ARDUINO)
    if (g_oled_mutex != 0) {
        xSemaphoreGive(g_oled_mutex);
    }
#endif

    return 0;
}





static int oled_ship_x_from_pos(
    const oled_ship_snapshot_t* ship,
    int canal_length
) {
    if (ship == 0) return OLED_CANAL_MARGIN_X;

    int len = canal_length;

    if (len <= 1) {
        len = 2;
    }

    int pos = ship->canal_pos;
    pos = clamp_int(pos, 0, len - 1);

    int x_min = OLED_CANAL_MARGIN_X;
    int x_max = OLED_CANAL_WIDTH - OLED_CANAL_MARGIN_X - OLED_SYMBOL_W;

    if (x_max < x_min) {
        x_max = x_min;
    }

    int range = x_max - x_min;

    return x_min + ((pos * range) / (len - 1));
}

static int oled_ship_y_for_lane(
    int index
) {
    (void)index;

    /*
     * Todos los barcos usan la misma línea central del canal.
     * Así se ven en hilera, no en paralelo.
     */
    int canal_center_y =
        (OLED_CANAL_TOP_Y + OLED_CANAL_BOTTOM_Y) / 2;

    int y = canal_center_y - (OLED_SYMBOL_H / 2);

    return clamp_int(
        y,
        OLED_CANAL_TOP_Y + 1,
        OLED_CANAL_BOTTOM_Y - OLED_SYMBOL_H - 1
    );
}

static void oled_draw_speed_trail(
    const oled_ship_snapshot_t* ship,
    int x,
    int y
) {
    if (ship == 0) return;

    int speed = ship->speed;

    if (speed <= 1) {
        return;
    }

    if (speed > 4) {
        speed = 4;
    }

    int center_y = y + (OLED_SYMBOL_H / 2);

    for (int k = 1; k < speed; k++) {
        int trail_x;

        if (ship->direction == DIR_LEFT_TO_RIGHT) {
            trail_x = x - (k * 3);
        } else {
            trail_x = x + OLED_SYMBOL_W + (k * 3);
        }

        if (trail_x >= OLED_CANAL_MARGIN_X &&
            trail_x < OLED_CANAL_WIDTH - OLED_CANAL_MARGIN_X) {

            platform_oled_draw_hline(
                trail_x,
                center_y,
                2
            );
        }
    }
}

/**
 * @brief Conveniencia: renderiza un barco (o canal vacío) vía lista de un elemento.
 */
void oled_canal_update_snapshot(
    int canal_length,
    const oled_ship_snapshot_t* pcb_snapshot
) {
    oled_canal_snapshot_list_t list;

    list.count = 0;

    if (pcb_snapshot != 0) {
        list.count = 1;
        list.ships[0] = *pcb_snapshot;
    }

    oled_canal_update_snapshot_list(
        canal_length,
        &list
    );
}

static void oled_swap_draw_items(
    oled_draw_item_t* a,
    oled_draw_item_t* b
) {
    if (a == 0 || b == 0) return;

    oled_draw_item_t tmp = *a;
    *a = *b;
    *b = tmp;
}

static void oled_sort_draw_items_front_to_back(
    oled_draw_item_t* items,
    int count,
    int direction
) {
    if (items == 0 || count <= 1) return;

    for (int i = 0; i < count - 1; i++) {
        for (int j = i + 1; j < count; j++) {
            int swap = 0;

            /*
             * IZQ -> DER:
             * el barco de adelante tiene mayor x.
             */
            if (direction == DIR_LEFT_TO_RIGHT) {
                if (items[j].raw_x > items[i].raw_x) {
                    swap = 1;
                }
            }

            /*
             * DER -> IZQ:
             * el barco de adelante tiene menor x.
             */
            else if (direction == DIR_RIGHT_TO_LEFT) {
                if (items[j].raw_x < items[i].raw_x) {
                    swap = 1;
                }
            }

            if (swap) {
                oled_swap_draw_items(
                    &items[i],
                    &items[j]
                );
            }
        }
    }
}

static void oled_apply_no_overlap_layout(
    oled_draw_item_t* items,
    int count,
    int direction
) {
    if (items == 0 || count <= 0) return;

    int x_min = OLED_CANAL_MARGIN_X;
    int x_max = OLED_CANAL_WIDTH - OLED_CANAL_MARGIN_X - OLED_SYMBOL_W;

    if (x_max < x_min) {
        x_max = x_min;
    }

    /*
     * Caso 1:
     * Los barcos avanzan de izquierda a derecha.
     * El de adelante está más a la derecha.
     * Los de atrás deben quedar a su izquierda.
     */
    if (direction == DIR_LEFT_TO_RIGHT) {
        int max_allowed_x = x_max;

        for (int i = 0; i < count; i++) {
            int x = items[i].raw_x;

            if (x > max_allowed_x) {
                x = max_allowed_x;
            }

            if (x < x_min) {
                /*
                 * Ya no cabe visualmente sin montarse.
                 * Se oculta para garantizar que no haya traslape.
                 */
                items[i].visible = 0;
                continue;
            }

            items[i].x = x;
            items[i].visible = 1;

            /*
             * El próximo barco, que viene atrás, debe terminar
             * antes de que empiece este dibujo.
             */
            max_allowed_x =
                x - OLED_SYMBOL_W - OLED_SYMBOL_GAP_X;
        }

        return;
    }

    /*
     * Caso 2:
     * Los barcos avanzan de derecha a izquierda.
     * El de adelante está más a la izquierda.
     * Los de atrás deben quedar a su derecha.
     */
    if (direction == DIR_RIGHT_TO_LEFT) {
        int min_allowed_x = x_min;

        for (int i = 0; i < count; i++) {
            int x = items[i].raw_x;

            if (x < min_allowed_x) {
                x = min_allowed_x;
            }

            if (x > x_max) {
                /*
                 * Ya no cabe visualmente sin montarse.
                 */
                items[i].visible = 0;
                continue;
            }

            items[i].x = x;
            items[i].visible = 1;

            /*
             * El próximo barco, que viene atrás, debe empezar
             * después de que termine este dibujo.
             */
            min_allowed_x =
                x + OLED_SYMBOL_W + OLED_SYMBOL_GAP_X;
        }

        return;
    }

    /*
     * Fallback defensivo.
     */
    for (int i = 0; i < count; i++) {
        items[i].x = clamp_int(
            items[i].raw_x,
            x_min,
            x_max
        );
        items[i].visible = 1;
    }
}