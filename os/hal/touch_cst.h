#ifndef TOUCH_CST_H
#define TOUCH_CST_H

#include <stdint.h>

typedef struct {
    uint8_t gesture;
    uint8_t points;
    uint8_t event; /* 0=down, 1=up, 2=contact */
    uint16_t x;
    uint16_t y;
} touch_point_t;

int touch_init(void);
int touch_irq_active(void);
int touch_read(touch_point_t *pt);

#endif
