#include "io/io_task.h"

#include "io/io_snapshot.h"
#include "io/leds_cola.h"
#include "io/oled_canal.h"

#include "os/app.h"
#include "os/os_log.h"
#include "os/os_sync.h"

#if defined(ARDUINO)

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static TaskHandle_t g_io_task_handle = 0;

#else

#include <pthread.h>

static pthread_t g_io_thread;

#endif

static volatile int g_io_task_running = 0;
static int g_io_interval_ms = 250;
static int g_oled_divider = 0;

#if defined(ARDUINO)
static void io_task_main(void* arg)
#else
static void* io_task_main(void* arg)
#endif
{
    (void)arg;

    leds_cola_init();
    oled_canal_init();

    while (g_io_task_running) {
        io_snapshot_t snapshot;

        if (app_copy_io_snapshot(&snapshot)) {
            /*
             * Estas funciones ya trabajan fuera del lock.
             * app_copy_io_snapshot() copia datos y suelta el recurso.
             */
            leds_cola_update(&snapshot.cola_leds);
            g_oled_divider++;

            if (g_oled_divider >= 2) {
                oled_canal_update(&snapshot.canal_oled);
                g_oled_divider = 0;
            }
        }

        os_sync_sleep_ms(g_io_interval_ms);
    }

#if defined(ARDUINO)
    g_io_task_handle = 0;
    vTaskDelete(0);
#else
    return 0;
#endif
}

int io_task_start(int interval_ms) {
    if (g_io_task_running) {
        return 1;
    }

    if (interval_ms > 0) {
        g_io_interval_ms = interval_ms;
    }
    g_oled_divider = 0;
    g_io_task_running = 1;

#if defined(ARDUINO)

    BaseType_t ok = xTaskCreatePinnedToCore(
        io_task_main,
        "io_task",
        4096,
        0,
        1,
        &g_io_task_handle,
        1
    );

    if (ok != pdPASS) {
        g_io_task_running = 0;
        os_log_error("IO_TASK: could not start FreeRTOS task");
        return 0;
    }

#else

    if (pthread_create(&g_io_thread, 0, io_task_main, 0) != 0) {
        g_io_task_running = 0;
        os_log_error("IO_TASK: could not start pthread");
        return 0;
    }

#endif

    os_log_info("IO_TASK: started interval_ms=%d", g_io_interval_ms);

    return 1;
}

void io_task_stop(void) {
    if (!g_io_task_running) {
        return;
    }

    g_io_task_running = 0;

#if defined(ARDUINO)

    /*
     * En FreeRTOS la tarea se autoelimina al salir del loop.
     * Se da un pequeño tiempo para que cierre.
     */
    os_sync_sleep_ms(g_io_interval_ms + 10);

#else

    (void)pthread_join(g_io_thread, 0);

#endif

    os_log_info("IO_TASK: stopped");
}

int io_task_is_running(void) {
    return g_io_task_running;
}