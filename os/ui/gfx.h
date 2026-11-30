#ifndef UI_GFX_H
#define UI_GFX_H

#include <stdint.h>

/* RGB565 Palette (Apple Watch OLED dark aesthetic) */
#define C_BLACK   0x0000U
#define C_CARD    0x18E3U /* #181C18 / #1C1C1E */
#define C_PILL    0x2965U /* #2C2C2E */
#define C_BORDER  0x39C7U /* #38383A */
#define C_WHITE   0xFFFFU
#define C_MUTED   0x8C71U /* #8E8E93 */
#define C_ORANGE  0xFCE1U /* #FF9F0A */
#define C_GREEN   0x368BU /* #30D158 */
#define C_BLUE    0x0C3FU /* #0A84FF */
#define C_RED     0xFA27U /* #FF453A */
#define C_CYAN    0x669FU /* #64D2FF */
#define C_YELLOW  0xFFE0U
#define C_PURPLE  0xBADFU /* #BF5AF2 */
#define C_DARKRED 0x4000U
#define C_TRANS   0x0001U /* sentinel: transparent bg */

#define GFX_STRIP_H 8

void gfx_set_fb(uint16_t *fb);
void gfx_strip_begin(int sy, uint16_t bg_color);
void gfx_strip_end(int sy);
void gfx_set_offset(int ox, int oy);

void gfx_clear(uint16_t color);
void gfx_pixel(int x, int y, uint16_t color);
void gfx_rect(int x, int y, int w, int h, uint16_t color);
void gfx_outline_rect(int x, int y, int w, int h, uint16_t color);
void gfx_round_rect(int x, int y, int w, int h, int r, uint16_t color);
void gfx_fill_circle(int cx, int cy, int r, uint16_t color);
void gfx_ring(int cx, int cy, int r_out, int r_in, uint16_t color);
void gfx_arc_progress(int cx, int cy, int r_out, int r_in, uint8_t pct, uint16_t fg, uint16_t bg);
void gfx_line(int x0, int y0, int x1, int y1, uint16_t color, int thick);

int gfx_text_width(const char *s, int scale);
void gfx_char(int x, int y, char c, uint16_t fg, uint16_t bg, int scale);
void gfx_text(int x, int y, const char *s, uint16_t fg, uint16_t bg, int scale);
void gfx_text_center(int cx, int y, const char *s, uint16_t fg, uint16_t bg, int scale);
void gfx_big_digit(int x, int y, int digit, uint16_t fg, uint16_t bg, int w, int h, int t);
void gfx_big_colon(int x, int y, uint16_t fg, uint16_t bg, int h, int t);
int gfx_sin_q10(int deg);
int gfx_cos_q10(int deg);

#endif
