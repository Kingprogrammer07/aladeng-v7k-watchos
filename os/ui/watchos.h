#ifndef UI_WATCHOS_H
#define UI_WATCHOS_H

#include <stdint.h>

typedef enum {
    SCR_FACE = 0,
    SCR_APPS,
    SCR_QUICK,
    SCR_STOPWATCH,
    SCR_TIMER,
    SCR_FLASHLIGHT,
    SCR_CALC,
    SCR_CLOCK_SET,
    SCR_SETTINGS
} watch_screen_t;

void watchos_init(void);
void watchos_tick(void);

#endif
