/**
 * @file platform_esp32_config_fs.cpp
 * @brief Implementación del acceso a archivos de configuración en ESP32.
 */

#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>

#include <stdio.h>
#include <string.h>

extern "C" {
    #include "../interface.h"
}

/*
 * Cuando la configuración se distribuye desde LittleFS o flash embebida,
 * esta sección habilita la lectura real desde la plataforma ESP32.
 */
#if defined(APP_CONFIG_SOURCE_LITTLEFS)

extern const uint8_t app_config_json_start[] asm("_binary_data_app_config_json_start");
extern const uint8_t app_config_json_end[] asm("_binary_data_app_config_json_end");

/**
 * @brief Indica si LittleFS ya fue montado correctamente.
 */
static int g_littlefs_mounted = 0;

/**
 * @brief Determina si la ruta corresponde al archivo principal de configuración.
 *
 * @param path Ruta candidata.
 * @return int 1 si la ruta apunta a app_config.json, 0 en caso contrario.
 */
static int platform_is_app_config_path(const char* path) {
    if (path == 0) return 0;

    // Se aceptan varios alias para facilitar compatibilidad entre entornos.
    return (strcmp(path, "/app_config.json") == 0) ||
           (strcmp(path, "app_config.json") == 0) ||
           (strcmp(path, "/data/app_config.json") == 0) ||
           (strcmp(path, "data/app_config.json") == 0);
}

/**
 * @brief Copia la configuración embebida dentro de la imagen de firmware.
 *
 * @param out Buffer de salida donde se copiará el contenido.
 * @param out_len Tamaño total del buffer de salida.
 * @return int Cantidad de bytes copiados, o -1 si la copia no es posible.
 */
static int platform_read_embedded_app_config(
    char* out,
    int out_len
) {
    if (out == 0 || out_len <= 1) return -1;

    const size_t embedded_len =
        (size_t)(app_config_json_end - app_config_json_start);

    if (embedded_len == 0) return -1;

    size_t copy_len = embedded_len;

    // Evita desbordar el buffer de salida y reserva espacio para el terminador.
    if (copy_len > (size_t)(out_len - 1)) {
        copy_len = (size_t)(out_len - 1);
    }

    memcpy(out, app_config_json_start, copy_len);
    out[copy_len] = '\0';

    return (int)copy_len;
}

/**
 * @brief Lee un archivo candidato desde LittleFS.
 *
 * @param candidate Ruta candidata a probar.
 * @param out Buffer donde se copiará el contenido leído.
 * @param out_len Tamaño del buffer de salida.
 * @return int Número de bytes leídos, o -1 en caso de error.
 */
static int platform_read_file_candidate(
    const char* candidate,
    char* out,
    int out_len
) {
    if (candidate == 0 || out == 0 || out_len <= 1) {
        return -1;
    }

    fs::File file = LittleFS.open(candidate, "r");

    if (!file) {
        return -1;
    }

    int total = 0;

    while (file.available() && total < (out_len - 1)) {
        int c = file.read();

        if (c < 0) {
            break;
        }

        out[total++] = (char)c;
    }

    out[total] = '\0';

    file.close();

    if (total <= 0) {
        return -1;
    }

    return total;
}

/**
 * @brief Intenta leer un archivo de configuración aplicando varias rutas alternativas.
 *
 * La función prueba la ruta original, una versión con barra inicial, el nombre
 * base del archivo y finalmente un alias directo de app_config.json.
 *
 * @param path Ruta solicitada originalmente.
 * @param out Buffer de salida donde se copiará el contenido.
 * @param out_len Tamaño del buffer de salida.
 * @return int Número de bytes leídos, o -1 si ninguna ruta pudo abrirse.
 */
static int platform_try_read_littlefs_file(
    const char* path,
    char* out,
    int out_len
) {
    if (path == 0 || out == 0 || out_len <= 1) return -1;

    char slash_path[128];
    char basename_path[128];

    const char* candidates[4];
    candidates[0] = path;
    candidates[1] = 0;
    candidates[2] = 0;
    candidates[3] = "/app_config.json";

    // Si la ruta llega sin barra inicial, se prueba también su variante absoluta.
    if (path[0] != '/') {
        snprintf(slash_path, sizeof(slash_path), "/%s", path);
        candidates[1] = slash_path;
    }

    // Si la ruta contiene subdirectorios, también se intenta con el nombre base.
    const char* last_slash = strrchr(path, '/');

    if (last_slash != 0 && *(last_slash + 1) != '\0') {
        snprintf(
            basename_path,
            sizeof(basename_path),
            "/%s",
            last_slash + 1
        );
        candidates[2] = basename_path;
    }

    for (int i = 0; i < 4; i++) {
        if (candidates[i] == 0) {
            continue;
        }

        // La primera coincidencia válida termina el proceso de búsqueda.
        int n = platform_read_file_candidate(
            candidates[i],
            out,
            out_len
        );

        if (n > 0) {
            platform_log("CFG: leído desde LittleFS");
            return n;
        }
    }

    return -1;
}

#endif

/**
 * @brief Inicializa el sistema de archivos usado por la plataforma ESP32.
 */
extern "C" void platform_filesystem_init(void) {
#if defined(APP_CONFIG_SOURCE_LITTLEFS)
    if (g_littlefs_mounted) {
        return;
    }

    if (LittleFS.begin(false)) {
        g_littlefs_mounted = 1;
        platform_log("CFG: LittleFS montado");
        return;
    }

    platform_log("CFG: LittleFS no disponible");
#endif
}

/**
 * @brief Lee un archivo de texto usando la política de almacenamiento configurada.
 *
 * Primero intenta acceder a LittleFS y, si corresponde al archivo de configuración,
 * usa un fallback embebido en flash cuando la lectura no está disponible.
 *
 * @param path Ruta del archivo solicitado.
 * @param out Buffer de salida donde se copiará el contenido.
 * @param out_len Tamaño total del buffer de salida.
 * @return int Número de bytes leídos, o -1 en caso de error.
 */
extern "C" int platform_read_text_file(
    const char* path,
    char* out,
    int out_len
) {
    if (path == 0 || out == 0 || out_len <= 1) {
        return -1;
    }

#if defined(APP_CONFIG_SOURCE_LITTLEFS)
    if (!g_littlefs_mounted) {
        // Se intenta montar bajo demanda para simplificar el arranque.
        platform_filesystem_init();
    }

    if (g_littlefs_mounted) {
        int n = platform_try_read_littlefs_file(
            path,
            out,
            out_len
        );

        if (n > 0) {
            return n;
        }
    }

    // Fallback para el archivo de configuración principal cuando LittleFS no responde.
    if (platform_is_app_config_path(path)) {
        int n = platform_read_embedded_app_config(
            out,
            out_len
        );

        if (n > 0) {
            platform_log("CFG: leído desde flash embebida fallback");
            return n;
        }
    }

    platform_log("CFG: no se pudo leer app_config.json");
    return -1;
#else
    // En configuraciones sin LittleFS esta ruta no está disponible.
    (void)path;
    (void)out;
    (void)out_len;
    return -1;
#endif
}