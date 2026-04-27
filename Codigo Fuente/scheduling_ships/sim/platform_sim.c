#include <stdio.h>
#include <unistd.h>
#include "../src/platform/interface.h"

void platform_log(const char* msg) {
    printf("%s\n", msg);
}

void platform_delay_ms(int ms) {
    usleep(ms * 1000);
}