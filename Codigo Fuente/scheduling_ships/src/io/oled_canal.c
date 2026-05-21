#include "io/oled_canal.h"

#include "os/os_log.h"
#include "os/os_sync.h"
#include "platform/interface.h"

#include <stdio.h>
#include <string.h>

/**
 * @file oled_canal.c
 * @brief Renderizado del canal, el flujo y las embarcaciones en la pantalla OLED.
 *
 * Este módulo recibe snapshots ya consolidados desde la capa de aplicación,
 * organiza la representación visual del canal y dibuja el estado activo de los
 * barcos, su prioridad, su dirección y los indicadores de contexto en OLED.
 *
 * El renderizado se apoya en la abstracción de plataforma para permanecer
 * independiente del hardware concreto.
 */

/**
 * @brief Coordenadas horizontales del canal visible en la pantalla OLED.
 *
 * `OLED_CANAL_X0` y `OLED_CANAL_X1` definen el tramo horizontal disponible
 * para dibujar el canal y distribuir los barcos sin invadir los márgenes.
 */
#define OLED_CANAL_X0 2
#define OLED_CANAL_X1 125
#define OLED_CANAL_Y 38

/**
 * @brief Ancho fijo del área horizontal reservada para cada barco.
 *
 * El hitbox total del barco es de 7 px para permitir que el identificador,
 * el marcador visual y la flecha convivan sin solaparse.
 */
#define OLED_SHIP_HITBOX_WIDTH 7
#define OLED_SHIP_HALF_WIDTH 3

/**
 * @brief Separación mínima entre centros de barcos para evitar solapes.
 *
 * Se reserva un hueco libre entre hitboxes para que la composición visual sea
 * estable incluso cuando los barcos están muy próximos entre sí.
 */
#define OLED_SHIP_GAP_PIXELS 2
#define OLED_SHIP_MIN_CENTER_DISTANCE \
    (OLED_SHIP_HITBOX_WIDTH + OLED_SHIP_GAP_PIXELS)

/**
 * @brief Posiciones verticales fijas de cada elemento del barco.
 *
 * Se usa un layout compacto para apilar el identificador, el marcador y la
 * flecha dentro de la franja vertical asignada al barco.
 */
#define OLED_SHIP_ID_Y      (OLED_CANAL_Y - 23)
#define OLED_SHIP_MARKER_Y  (OLED_CANAL_Y - 16)
#define OLED_SHIP_ARROW_Y   (OLED_CANAL_Y - 7)

static os_mutex_t g_oled_canal_mutex;
static int g_oled_canal_mutex_ready = 0;
static int g_oled_canal_initialized = 0;

static int g_last_canal_len = 0;
static oled_canal_snapshot_list_t g_last_snapshot_list;

/**
 * @brief Describe un barco ya preparado para el ordenado y el dibujo.
 *
 * El campo `natural_x` conserva la posición derivada del canal, mientras que
 * `center_x` representa la posición final ajustada para mantener la separación
 * mínima entre elementos.
 */
typedef struct {
    const oled_ship_snapshot_t* ship;

    int natural_x;
    int center_x;

    int reserved_left;
    int reserved_right;
} oled_ship_draw_item_t;

/**
 * @brief Inicializa el mutex interno la primera vez que se necesita.
 *
 * La inicialización es idempotente y solo marca el mutex como listo si la
 * capa de sincronización lo crea correctamente.
 */
static void oled_canal_init_mutex_once(void) {
    if (g_oled_canal_mutex_ready) {
        return;
    }

    if (os_mutex_init(&g_oled_canal_mutex)) {
        g_oled_canal_mutex_ready = 1;
    }
}

/**
 * @brief Convierte la dirección lógica del canal al código usado por la plataforma.
 *
 * @param direction Dirección abstracta del flujo de barcos.
 * @return 0 para LTR, 1 para RTL y -1 cuando la dirección no es válida.
 */
static int oled_canal_platform_direction(
    ship_direction_t direction
) {
    if (direction == SHIP_DIRECTION_LTR) {
        return 0;
    }

    if (direction == SHIP_DIRECTION_RTL) {
        return 1;
    }

    return -1;
}

/**
 * @brief Limita un entero a un rango cerrado.
 *
 * @param value Valor original.
 * @param min_value Cota inferior.
 * @param max_value Cota superior.
 * @return Valor recortado al rango solicitado.
 */
static int oled_clamp_int(
    int value,
    int min_value,
    int max_value
) {
    if (value < min_value) {
        return min_value;
    }

    if (value > max_value) {
        return max_value;
    }

    return value;
}

/**
 * @brief Mapea una posición del canal a una coordenada horizontal de la OLED.
 *
 * La función invierte el sentido de la posición para que la representación en
 * pantalla siga la orientación lógica del flujo esperado por la UI.
 *
 * @param canal_pos Posición lógica dentro del canal.
 * @param position_count Cantidad total de posiciones disponibles.
 * @return Coordenada X dentro del rango visible de la pantalla.
 */
static int oled_map_canal_pos_to_x(
    int canal_pos,
    int position_count
) {
    if (position_count <= 1) {
        return OLED_CANAL_X0;
    }

    if (canal_pos < 0) {
        canal_pos = 0;
    }

    if (canal_pos >= position_count) {
        canal_pos = position_count - 1;
    }

    int width = OLED_CANAL_X1 - OLED_CANAL_X0;

    /*
     * Invertido a propósito:
     *
     * canal_pos = position_count - 1 -> izquierda OLED
     * canal_pos = 0                  -> derecha OLED
     *
     * Así:
     * LtR: 127,126,125... se ve izquierda -> derecha
     * RtL: 0,1,2... se ve derecha -> izquierda
     */
    return OLED_CANAL_X0 +
        ((position_count - 1 - canal_pos) * width) /
        (position_count - 1);
}

/**
 * @brief Dibuja un pixel individual usando la abstracción de plataforma.
 *
 * @param x Coordenada horizontal.
 * @param y Coordenada vertical.
 */
static void oled_draw_pixel(
    int x,
    int y
) {
    platform_oled_draw_box(x, y, 1, 1);
}

/**
 * @brief Tabla compacta de dígitos 3x5 usada para dibujar identificadores.
 *
 * Cada fila codifica tres columnas mediante bits para obtener una fuente
 * mínima adecuada al ancho disponible del barco.
 */
static const unsigned char OLED_DIGITS_3X5[10][5] = {
    { 0x7, 0x5, 0x5, 0x5, 0x7 }, /* 0 */
    { 0x2, 0x6, 0x2, 0x2, 0x7 }, /* 1 */
    { 0x7, 0x1, 0x7, 0x4, 0x7 }, /* 2 */
    { 0x7, 0x1, 0x7, 0x1, 0x7 }, /* 3 */
    { 0x5, 0x5, 0x7, 0x1, 0x1 }, /* 4 */
    { 0x7, 0x4, 0x7, 0x1, 0x7 }, /* 5 */
    { 0x7, 0x4, 0x7, 0x5, 0x7 }, /* 6 */
    { 0x7, 0x1, 0x1, 0x1, 0x1 }, /* 7 */
    { 0x7, 0x5, 0x7, 0x5, 0x7 }, /* 8 */
    { 0x7, 0x5, 0x7, 0x1, 0x7 }  /* 9 */
};

/**
 * @brief Dibuja un dígito individual en formato 3x5.
 *
 * @param x Coordenada X del origen del dígito.
 * @param y Coordenada Y del origen del dígito.
 * @param digit Dígito a renderizar entre 0 y 9.
 */
static void oled_draw_digit_3x5(
    int x,
    int y,
    int digit
) {
    if (digit < 0 || digit > 9) {
        return;
    }

    for (int row = 0; row < 5; row++) {
        unsigned char bits = OLED_DIGITS_3X5[digit][row];

        for (int col = 0; col < 3; col++) {
            if ((bits & (1 << (2 - col))) != 0) {
                oled_draw_pixel(x + col, y + row);
            }
        }
    }
}

/**
 * @brief Dibuja un identificador de barco con ancho compacto.
 *
 * Si el identificador supera dos dígitos, se muestran únicamente los dos
 * últimos para conservar la composición dentro del hitbox disponible.
 *
 * @param center_x Centro horizontal reservado para el barco.
 * @param y Coordenada vertical donde se dibuja el texto.
 * @param id Identificador del barco.
 */
static void oled_draw_ship_id_compact(
    int center_x,
    int y,
    int id
) {
    if (id < 0) {
        id = 0;
    }

    /*
     * Máximo 2 dígitos dentro de 7 px.
     * Si id >= 100, se muestran los últimos dos dígitos.
     */
    id = id % 100;

    if (id < 10) {
        oled_draw_digit_3x5(center_x - 1, y, id);
        return;
    }

    int tens = id / 10;
    int ones = id % 10;

    /*
     * 2 dígitos:
     *   primer dígito:  x-3..x-1
     *   espacio:        x
     *   segundo dígito: x+1..x+3
     */
    oled_draw_digit_3x5(center_x - 3, y, tens);
    oled_draw_digit_3x5(center_x + 1, y, ones);
}

/**
 * @brief Dibuja una flecha compacta apuntando hacia la derecha.
 *
 * @param x Coordenada X de origen.
 * @param y Coordenada Y de origen.
 */
static void oled_draw_arrow_right_5x5(
    int x,
    int y
) {
    static const unsigned char rows[5] = {
        0x04, /* 00100 */
        0x02, /* 00010 */
        0x1F, /* 11111 */
        0x02, /* 00010 */
        0x04  /* 00100 */
    };

    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 5; col++) {
            if ((rows[row] & (1 << (4 - col))) != 0) {
                oled_draw_pixel(x + col, y + row);
            }
        }
    }
}

/**
 * @brief Dibuja una flecha compacta apuntando hacia la izquierda.
 *
 * @param x Coordenada X de origen.
 * @param y Coordenada Y de origen.
 */
static void oled_draw_arrow_left_5x5(
    int x,
    int y
) {
    static const unsigned char rows[5] = {
        0x04, /* 00100 */
        0x08, /* 01000 */
        0x1F, /* 11111 */
        0x08, /* 01000 */
        0x04  /* 00100 */
    };

    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 5; col++) {
            if ((rows[row] & (1 << (4 - col))) != 0) {
                oled_draw_pixel(x + col, y + row);
            }
        }
    }
}

/**
 * @brief Patrón de bitmap para dibujar un triángulo relleno orientado hacia arriba.
 */
static const unsigned char OLED_TRIANGLE_UP_7X7[] = {
    0x08,
    0x1C,
    0x3E,
    0x7F,
    0x7F,
    0x7F,
    0x7F
};

/**
 * @brief Dibuja un triángulo relleno 7x7 orientado hacia arriba.
 *
 * @param x Coordenada X de origen.
 * @param y Coordenada Y de origen.
 */
static void oled_draw_filled_up_triangle_7x7(
    int x,
    int y
) {
    platform_oled_draw_bitmap(
        x,
        y,
        7,
        7,
        OLED_TRIANGLE_UP_7X7
    );
}

/**
 * @brief Actualiza los límites reservados del barco a partir de su centro.
 *
 * @param item Elemento de dibujo cuyo rango horizontal se recalcula.
 */
static void oled_update_reserved_bounds(
    oled_ship_draw_item_t* item
) {
    if (item == 0) {
        return;
    }

    item->reserved_left = item->center_x - OLED_SHIP_HALF_WIDTH;
    item->reserved_right = item->center_x + OLED_SHIP_HALF_WIDTH;
}

/**
 * @brief Ordena los elementos por su posición natural en X.
 *
 * @param items Arreglo de elementos de dibujo.
 * @param count Cantidad de elementos en el arreglo.
 */
static void oled_sort_ship_draw_items_by_x(
    oled_ship_draw_item_t* items,
    int count
) {
    if (items == 0 || count <= 1) {
        return;
    }

    for (int i = 1; i < count; i++) {
        oled_ship_draw_item_t key = items[i];
        int j = i - 1;

        while (j >= 0 && items[j].natural_x > key.natural_x) {
            items[j + 1] = items[j];
            j--;
        }

        items[j + 1] = key;
    }
}

/**
 * @brief Verifica que los elementos no se solapen horizontalmente.
 *
 * @param items Arreglo de elementos de dibujo.
 * @param count Cantidad de elementos en el arreglo.
 * @return 1 si no hay solape, 0 si la separación mínima no se cumple.
 */
static int oled_verify_no_overlap(
    oled_ship_draw_item_t* items,
    int count
) {
    if (items == 0 || count <= 1) {
        return 1;
    }

    for (int i = 0; i < count; i++) {
        oled_update_reserved_bounds(&items[i]);
    }

    for (int i = 1; i < count; i++) {
        int previous_right = items[i - 1].reserved_right;
        int current_left = items[i].reserved_left;

        /*
         * Deben quedar OLED_SHIP_GAP_PIXELS pixeles libres entre hitboxes.
         */
        if (current_left <= previous_right + OLED_SHIP_GAP_PIXELS) {
            return 0;
        }
    }

    return 1;
}

/**
 * @brief Reubica los barcos en posiciones seguras predecibles.
 *
 * Esta ruta se usa como respaldo cuando la distribución natural no logra
 * respetar la distancia mínima entre centros.
 *
 * @param items Arreglo de elementos de dibujo.
 * @param count Cantidad de elementos.
 */
static void oled_place_items_in_safe_slots(
    oled_ship_draw_item_t* items,
    int count
) {
    if (items == 0 || count <= 0) {
        return;
    }

    const int min_center = OLED_CANAL_X0 + OLED_SHIP_HALF_WIDTH;
    const int max_center = OLED_CANAL_X1 - OLED_SHIP_HALF_WIDTH;

    /*
     * Con 14 barcos:
     *   min_center = 5
     *   max_center = 122
     *   13 * 9 = 117
     *   5 + 117 = 122
     *
     * Por lo tanto, hasta 14 barcos caben exactamente sin solaparse.
     */
    for (int i = 0; i < count; i++) {
        int slot_x = min_center + (i * OLED_SHIP_MIN_CENTER_DISTANCE);

        if (slot_x > max_center) {
            slot_x = max_center;
        }

        items[i].center_x = slot_x;
        oled_update_reserved_bounds(&items[i]);
    }
}

/**
 * @brief Aplica una separación horizontal mínima entre los elementos.
 *
 * El algoritmo primero intenta conservar las posiciones naturales y luego
 * compacta o reubica los barcos si se detecta que la distancia no cumple la
 * separación mínima exigida por el layout visual.
 *
 * @param items Arreglo de elementos de dibujo.
 * @param count Cantidad de elementos.
 */
static void oled_apply_min_horizontal_separation(
    oled_ship_draw_item_t* items,
    int count
) {
    if (items == 0 || count <= 0) {
        return;
    }

    const int min_center = OLED_CANAL_X0 + OLED_SHIP_HALF_WIDTH;
    const int max_center = OLED_CANAL_X1 - OLED_SHIP_HALF_WIDTH;

    for (int i = 0; i < count; i++) {
        items[i].center_x = oled_clamp_int(
            items[i].natural_x,
            min_center,
            max_center
        );

        oled_update_reserved_bounds(&items[i]);
    }

    /*
     * Pasada izquierda -> derecha.
     */
    for (int i = 1; i < count; i++) {
        int min_allowed_center =
            items[i - 1].center_x + OLED_SHIP_MIN_CENTER_DISTANCE;

        if (items[i].center_x < min_allowed_center) {
            items[i].center_x = min_allowed_center;
            oled_update_reserved_bounds(&items[i]);
        }
    }

    /*
     * Si el último se salió, compactar derecha -> izquierda.
     */
    if (items[count - 1].center_x > max_center) {
        items[count - 1].center_x = max_center;
        oled_update_reserved_bounds(&items[count - 1]);

        for (int i = count - 2; i >= 0; i--) {
            int max_allowed_center =
                items[i + 1].center_x - OLED_SHIP_MIN_CENTER_DISTANCE;

            if (items[i].center_x > max_allowed_center) {
                items[i].center_x = max_allowed_center;
                oled_update_reserved_bounds(&items[i]);
            }
        }
    }

    /*
     * Si por compactación el primero se salió, usar slots seguros.
     */
    if (items[0].center_x < min_center) {
        oled_place_items_in_safe_slots(items, count);
        return;
    }

    /*
     * Verificación final obligatoria.
     * Si algo no cumple, se fuerza distribución segura.
     */
    if (!oled_verify_no_overlap(items, count)) {
        oled_place_items_in_safe_slots(items, count);
    }
}

/**
 * @brief Dibuja el marcador visual de un barco individual.
 *
 * El marcador cambia de forma según la prioridad y añade una flecha que
 * representa la dirección del barco.
 *
 * @param item Elemento ya posicionado y listo para dibujar.
 */
static void oled_draw_ship_marker(
    const oled_ship_draw_item_t* item
) {
    if (item == 0 || item->ship == 0) {
        return;
    }

    const oled_ship_snapshot_t* ship = item->ship;

    int x = item->center_x;

    /*
     * ID compacto dentro del hitbox horizontal 7px.
     */
    oled_draw_ship_id_compact(
        x,
        OLED_SHIP_ID_Y,
        ship->id
    );

    /*
     * Prioridad:
     * 1 = cuadro vacío 7x7
     * 2 = cuadro lleno 7x7
     * 3 = triángulo lleno 7x7 con punta hacia arriba
     */
    if (ship->priority == 1) {
        platform_oled_draw_frame(
            x - OLED_SHIP_HALF_WIDTH,
            OLED_SHIP_MARKER_Y,
            7,
            7
        );
    } else if (ship->priority == 2) {
        platform_oled_draw_box(
            x - OLED_SHIP_HALF_WIDTH,
            OLED_SHIP_MARKER_Y,
            7,
            7
        );
    } else if (ship->priority == 3) {
        oled_draw_filled_up_triangle_7x7(
            x - OLED_SHIP_HALF_WIDTH,
            OLED_SHIP_MARKER_Y
        );
    } else {
        platform_oled_draw_frame(
            x - OLED_SHIP_HALF_WIDTH,
            OLED_SHIP_MARKER_Y,
            7,
            7
        );

        platform_oled_draw_box(
            x - 1,
            OLED_SHIP_MARKER_Y + 2,
            3,
            3
        );
    }

    /*
     * Flecha compacta dentro del mismo hitbox horizontal.
     */
    if (ship->direction == SHIP_DIRECTION_LTR) {
        oled_draw_arrow_right_5x5(x - 2, OLED_SHIP_ARROW_Y);
    } else if (ship->direction == SHIP_DIRECTION_RTL) {
        oled_draw_arrow_left_5x5(x - 2, OLED_SHIP_ARROW_Y);
    }
}

/**
 * @brief Renderiza toda la escena del canal en una sola pasada de frame.
 *
 * Dibuja indicadores de estado, la línea del canal, los barcos activos y el
 * pie informativo con tick y nombre del scheduler.
 *
 * @param snapshot Snapshot consolidado de la escena a representar.
 */
static void oled_draw_canal_scene(
    const canal_oled_snapshot_t* snapshot
) {
    char line[32];

    platform_oled_begin_frame();

    snprintf(
        line,
        sizeof(line),
        "L:%d R:%d A:%d",
        snapshot->ready_left_count,
        snapshot->ready_right_count,
        snapshot->active_count
    );

    platform_oled_draw_text(0, 8, line);

    if (snapshot->intrusion_active) {
    platform_oled_draw_text(98, 8, "INTR");
    }

    platform_oled_draw_hline(
        OLED_CANAL_X0,
        OLED_CANAL_Y,
        OLED_CANAL_X1 - OLED_CANAL_X0
    );

    platform_oled_draw_vline(OLED_CANAL_X0, OLED_CANAL_Y - 3, 7);
    platform_oled_draw_vline(OLED_CANAL_X1, OLED_CANAL_Y - 3, 7);

    oled_ship_draw_item_t items[OLED_CANAL_MAX_SHIPS];

    int draw_count = snapshot->active_ships.count;

    if (draw_count < 0) {
        draw_count = 0;
    }

    if (draw_count > OLED_CANAL_MAX_SHIPS) {
        draw_count = OLED_CANAL_MAX_SHIPS;
    }

    for (int i = 0; i < draw_count; i++) {
        const oled_ship_snapshot_t* ship =
            &snapshot->active_ships.ships[i];

        items[i].ship = ship;

        items[i].natural_x = oled_map_canal_pos_to_x(
            ship->canal_pos,
            snapshot->position_count
        );

        items[i].center_x = items[i].natural_x;
        oled_update_reserved_bounds(&items[i]);
    }

    oled_sort_ship_draw_items_by_x(items, draw_count);
    oled_apply_min_horizontal_separation(items, draw_count);

    for (int i = 0; i < draw_count; i++) {
        oled_draw_ship_marker(&items[i]);
    }

    const char* scheduler_name =
        snapshot->scheduler_name != 0 ? snapshot->scheduler_name : "?";

    snprintf(
        line,
        sizeof(line),
        "t:%d %s",
        snapshot->current_tick,
        scheduler_name
    );

    platform_oled_draw_text(0, 63, line);

    platform_oled_end_frame();
}

/**
 * @brief Inicializa el subsistema OLED del canal.
 *
 * Prepara sincronización, limpia el estado cacheado y deja el hardware listo
 * para recibir actualizaciones periódicas.
 */
void oled_canal_init(void) {
    if (g_oled_canal_initialized) {
        return;
    }

    oled_canal_init_mutex_once();

    if (g_oled_canal_mutex_ready) {
        os_mutex_lock(&g_oled_canal_mutex);
    }

    g_last_canal_len = 0;
    memset(&g_last_snapshot_list, 0, sizeof(g_last_snapshot_list));

    if (g_oled_canal_mutex_ready) {
        os_mutex_unlock(&g_oled_canal_mutex);
    }

    platform_oled_init();

    g_oled_canal_initialized = 1;

    os_log_info("OLED_CANAL: initialized");
}

/**
 * @brief Actualiza la escena OLED a partir de un snapshot del canal.
 *
 * La función valida y normaliza datos críticos, guarda la lista activa para
 * consultas posteriores y después delega el renderizado al helper de escena.
 *
 * @param snapshot Snapshot de entrada generado por la capa de aplicación.
 */
void oled_canal_update(
    const canal_oled_snapshot_t* snapshot
) {
    if (snapshot == 0) return;

    oled_canal_init();

    canal_oled_snapshot_t safe = *snapshot;

    if (safe.active_ships.count < 0) {
        safe.active_ships.count = 0;
    }

    if (safe.active_ships.count > OLED_CANAL_MAX_SHIPS) {
        safe.active_ships.count = OLED_CANAL_MAX_SHIPS;
    }

    /* Evita estados inválidos antes de renderizar. */
    if (safe.position_count <= 0) {
        safe.position_count = 1;
    }

    if (safe.scheduler_name == 0) {
        safe.scheduler_name = "?";
    }

    if (safe.flow_policy_name == 0) {
        safe.flow_policy_name = "?";
    }

    if (g_oled_canal_mutex_ready) {
        os_mutex_lock(&g_oled_canal_mutex);
    }

    g_last_canal_len = safe.position_count;
    g_last_snapshot_list = safe.active_ships;

    if (g_oled_canal_mutex_ready) {
        os_mutex_unlock(&g_oled_canal_mutex);
    }

    platform_set_canal_direction(
        oled_canal_platform_direction(safe.active_direction)
    );

    oled_draw_canal_scene(&safe);

    os_log_info(
        "OLED_CANAL: tick=%d intr=%d scheduler=%s flow=%s dir=%s active=%d/%d positions=%d readyL=%d readyR=%d completed=%d/%d ships_on_oled=%d",
        safe.current_tick,
        safe.intrusion_active,
        safe.scheduler_name,
        safe.flow_policy_name,
        ship_direction_to_string(safe.active_direction),
        safe.active_count,
        safe.max_active_ships,
        safe.position_count,
        safe.ready_left_count,
        safe.ready_right_count,
        safe.completed_count,
        safe.total_ships,
        safe.active_ships.count
    );
}

/**
 * @brief Devuelve la última lista de barcos mostrada en la OLED.
 *
 * @param canal_len_out Recibe la cantidad de posiciones del canal almacenada.
 * @param list_out Recibe la copia del último snapshot list renderizado.
 * @return 0 en éxito, -1 si alguno de los parámetros es nulo.
 */
int oled_canal_get_last_snapshot_list(
    int* canal_len_out,
    oled_canal_snapshot_list_t* list_out
) {
    if (canal_len_out == 0 || list_out == 0) {
        return -1;
    }

    oled_canal_init_mutex_once();

    if (g_oled_canal_mutex_ready) {
        os_mutex_lock(&g_oled_canal_mutex);
    }

    *canal_len_out = g_last_canal_len;
    *list_out = g_last_snapshot_list;

    if (g_oled_canal_mutex_ready) {
        os_mutex_unlock(&g_oled_canal_mutex);
    }

    return 0;
}