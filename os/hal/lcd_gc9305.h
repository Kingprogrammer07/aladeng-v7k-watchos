#ifndef LCD_GC9305_H
#define LCD_GC9305_H

#include <stdint.h>

#define LCD_WIDTH   240
#define LCD_HEIGHT  240
#define LCD_Y_OFS   80

void lcd_init(void);
uint32_t lcd_read_id(void);
void lcd_backlight(int on, uint8_t level_0_to_6);
void lcd_sleep(int enter_sleep);
void lcd_set_window(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2);
void lcd_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void lcd_blit_rgb565(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *pixels);
void lcd_dma_composite(const uint16_t *fb0, int ox0, int oy0,
                       const uint16_t *fb1, int ox1, int oy1);

#endif
