#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>

#include <stdio.h>
#include <string.h>

extern "C" {
    #include "../interface.h"
}

#if defined(APP_CONFIG_SOURCE_LITTLEFS)

extern const uint8_t app_config_json_start[] asm("_binary_data_app_config_json_start");
extern const uint8_t app_config_json_end[] asm("_binary_data_app_config_json_end");

static int g_littlefs_mounted = 0;

static int platform_is_app_config_path(const char* path) {
    if (path == 0) return 0;

    return (strcmp(path, "/app_config.json") == 0) ||
           (strcmp(path, "app_config.json") == 0) ||
           (strcmp(path, "/data/app_config.json") == 0) ||
           (strcmp(path, "data/app_config.json") == 0);
}

static int platform_read_embedded_app_config(
    char* out,
    int out_len
) {
    if (out == 0 || out_len <= 1) return -1;

    const size_t embedded_len =
        (size_t)(app_config_json_end - app_config_json_start);

    if (embedded_len == 0) return -1;

    size_t copy_len = embedded_len;

    if (copy_len > (size_t)(out_len - 1)) {
        copy_len = (size_t)(out_len - 1);
    }

    memcpy(out, app_config_json_start, copy_len);
    out[copy_len] = '\0';

    return (int)copy_len;
}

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

    if (path[0] != '/') {
        snprintf(slash_path, sizeof(slash_path), "/%s", path);
        candidates[1] = slash_path;
    }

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
    (void)path;
    (void)out;
    (void)out_len;
    return -1;
#endif
}