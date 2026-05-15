#include "os/os_sync.h"


// Nuevas importaciones ULT
#include <ul_thread_sync.h>

void os_sync_init(void) {
    ul_thread_sync_init();
}

void os_sync_lock(void) {
    ul_thread_sync_lock();
}

void os_sync_unlock(void) {
    ul_thread_sync_unlock();
}