#include "gfx.h"
#include "hal/lcd_gc9305.h"

/* Compact 5x7 ASCII font (0x20..0x7E) stored column-by-column */
static const uint8_t font5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /*   */
    {0x00,0x00,0x5F,0x00,0x00}, /* ! */
    {0x00,0x07,0x00,0x07,0x00}, /* " */
    {0x14,0x7F,0x14,0x7F,0x14}, /* # */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* $ */
    {0x23,0x13,0x08,0x64,0x62}, /* % */
    {0x36,0x49,0x55,0x22,0x50}, /* & */
    {0x00,0x05,0x03,0x00,0x00}, /* ' */
    {0x00,0x1C,0x22,0x41,0x00}, /* ( */
    {0x00,0x41,0x22,0x1C,0x00}, /* ) */
    {0x14,0x08,0x3E,0x08,0x14}, /* * */
    {0x08,0x08,0x3E,0x08,0x08}, /* + */
    {0x00,0x50,0x30,0x00,0x00}, /* , */
    {0x08,0x08,0x08,0x08,0x08}, /* - */
    {0x00,0x60,0x60,0x00,0x00}, /* . */
    {0x20,0x10,0x08,0x04,0x02}, /* / */
    {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */
    {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46}, /* 2 */
    {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */
    {0x27,0x45,0x45,0x45,0x39}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */
    {0x01,0x71,0x09,0x05,0x03}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36}, /* 8 */
    {0x06,0x49,0x49,0x29,0x1E}, /* 9 */
    {0x00,0x36,0x36,0x00,0x00}, /* : */
    {0x00,0x56,0x36,0x00,0x00}, /* ; */
    {0x08,0x14,0x22,0x41,0x00}, /* < */
    {0x14,0x14,0x14,0x14,0x14}, /* = */
    {0x00,0x41,0x22,0x14,0x08}, /* > */
    {0x02,0x01,0x51,0x09,0x06}, /* ? */
    {0x32,0x49,0x79,0x41,0x3E}, /* @ */
    {0x7E,0x11,0x11,0x11,0x7E}, /* A */
    {0x7F,0x49,0x49,0x49,0x36}, /* B */
    {0x3E,0x41,0x41,0x41,0x22}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C}, /* D */
    {0x7F,0x49,0x49,0x49,0x41}, /* E */
    {0x7F,0x09,0x09,0x09,0x01}, /* F */
    {0x3E,0x41,0x49,0x49,0x7A}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F}, /* H */
    {0x00,0x41,0x7F,0x41,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01}, /* J */
    {0x7F,0x08,0x14,0x22,0x41}, /* K */
    {0x7F,0x40,0x40,0x40,0x40}, /* L */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F}, /* N */
    {0x3E,0x41,0x41,0x41,0x3E}, /* O */
    {0x7F,0x09,0x09,0x09,0x06}, /* P */
    {0x3E,0x41,0x51,0x21,0x5E}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46}, /* R */
    {0x46,0x49,0x49,0x49,0x31}, /* S */
    {0x01,0x01,0x7F,0x01,0x01}, /* T */
    {0x3F,0x40,0x40,0x40,0x3F}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F}, /* V */
    {0x3F,0x40,0x38,0x40,0x3F}, /* W */
    {0x63,0x14,0x08,0x14,0x63}, /* X */
    {0x07,0x08,0x70,0x08,0x07}, /* Y */
    {0x61,0x51,0x49,0x45,0x43}, /* Z */
    {0x00,0x7F,0x41,0x41,0x00}, /* [ */
    {0x02,0x04,0x08,0x10,0x20}, /* \ */
    {0x00,0x41,0x41,0x7F,0x00}, /* ] */
    {0x04,0x02,0x01,0x02,0x04}, /* ^ */
    {0x40,0x40,0x40,0x40,0x40}, /* _ */
    {0x00,0x01,0x02,0x04,0x00}, /* ` */
    {0x20,0x54,0x54,0x54,0x78}, /* a */
    {0x7F,0x48,0x44,0x44,0x38}, /* b */
    {0x38,0x44,0x44,0x44,0x20}, /* c */
    {0x38,0x44,0x44,0x48,0x7F}, /* d */
    {0x38,0x54,0x54,0x54,0x18}, /* e */
    {0x08,0x7E,0x09,0x01,0x02}, /* f */
    {0x0C,0x52,0x52,0x52,0x3E}, /* g */
    {0x7F,0x08,0x04,0x04,0x78}, /* h */
    {0x00,0x44,0x7D,0x40,0x00}, /* i */
    {0x20,0x40,0x44,0x3D,0x00}, /* j */
    {0x7F,0x10,0x28,0x44,0x00}, /* k */
    {0x00,0x41,0x7F,0x40,0x00}, /* l */
    {0x7C,0x04,0x18,0x04,0x78}, /* m */
    {0x7C,0x08,0x04,0x04,0x78}, /* n */
    {0x38,0x44,0x44,0x44,0x38}, /* o */
    {0x7C,0x14,0x14,0x14,0x08}, /* p */
    {0x08,0x14,0x14,0x18,0x7C}, /* q */
    {0x7C,0x08,0x04,0x04,0x08}, /* r */
    {0x48,0x54,0x54,0x54,0x20}, /* s */
    {0x04,0x3F,0x44,0x40,0x20}, /* t */
    {0x3C,0x40,0x40,0x20,0x7C}, /* u */
    {0x1C,0x20,0x40,0x20,0x1C}, /* v */
    {0x3C,0x40,0x30,0x40,0x3C}, /* w */
    {0x44,0x28,0x10,0x28,0x44}, /* x */
    {0x0C,0x50,0x50,0x50,0x3C}, /* y */
    {0x44,0x64,0x54,0x4C,0x44}, /* z */
    {0x00,0x08,0x36,0x41,0x00}, /* { */
    {0x00,0x00,0x7F,0x00,0x00}, /* | */
    {0x00,0x41,0x36,0x08,0x00}, /* } */
    {0x08,0x08,0x2A,0x1C,0x08}, /* ~ */
};

/* Direct PSRAM framebuffer (240x240) OR fallback 8-row SRAM strip buffer */
static uint16_t g_strip[LCD_WIDTH * GFX_STRIP_H];
static uint16_t *g_fb = 0;
static uint8_t g_use_strip = 0;
static int g_strip_y = 0;
static int g_off_x = 0;
static int g_off_y = 0;

void gfx_set_fb(uint16_t *fb) {
    g_fb = fb;
    g_use_strip = 0;
}

void gfx_set_offset(int ox, int oy) {
    g_off_x = ox;
    g_off_y = oy;
}

void gfx_strip_begin(int sy, uint16_t bg_color) {
    g_fb = 0;
    g_use_strip = 1;
    g_strip_y = sy;
    uint32_t *p32 = (uint32_t *)g_strip;
    uint32_t c32 = ((uint32_t)bg_color << 16) | bg_color;
    for (int i = 0; i < (LCD_WIDTH * GFX_STRIP_H) / 2; i++) {
        p32[i] = c32;
    }
}

void gfx_strip_end(int sy) {
    g_use_strip = 0;
    int h = LCD_HEIGHT - sy;
    if (h > GFX_STRIP_H) h = GFX_STRIP_H;
    if (h > 0) {
        lcd_blit_rgb565(0, (uint16_t)sy, LCD_WIDTH, (uint16_t)h, g_strip);
    }
}

static uint32_t isqrt_u32(uint32_t n) {
    uint32_t r = 0;
    uint32_t bit = 1UL << 14;
    while (bit > n) bit >>= 2;
    while (bit != 0) {
        if (n >= r + bit) {
            n -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

void gfx_clear(uint16_t color) {
    if (g_fb) {
        uint32_t *p32 = (uint32_t *)g_fb;
        uint32_t c32 = ((uint32_t)color << 16) | color;
        for (int i = 0; i < (LCD_WIDTH * LCD_HEIGHT) / 2; i++) {
            p32[i] = c32;
        }
        return;
    }
    if (g_use_strip) {
        gfx_strip_begin(g_strip_y, color);
        return;
    }
    lcd_fill_rect(0, 0, LCD_WIDTH, LCD_HEIGHT, color);
}

void gfx_pixel(int x, int y, uint16_t color) {
    gfx_rect(x, y, 1, 1, color);
}

void gfx_rect(int x, int y, int w, int h, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    x += g_off_x;
    y += g_off_y;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x >= LCD_WIDTH || y >= LCD_HEIGHT || w <= 0 || h <= 0) return;
    if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;

    if (g_fb) {
        for (int yy = y; yy < y + h; yy++) {
            uint16_t *row = &g_fb[yy * LCD_WIDTH + x];
            for (int xx = 0; xx < w; xx++) row[xx] = color;
        }
        return;
    }

    if (g_use_strip) {
        int y0 = (y > g_strip_y) ? y : g_strip_y;
        int y1 = y + h;
        int sy1 = g_strip_y + GFX_STRIP_H;
        if (sy1 > LCD_HEIGHT) sy1 = LCD_HEIGHT;
        if (y1 > sy1) y1 = sy1;
        for (int yy = y0; yy < y1; yy++) {
            uint16_t *row = &g_strip[(yy - g_strip_y) * LCD_WIDTH + x];
            for (int xx = 0; xx < w; xx++) row[xx] = color;
        }
        return;
    }
    lcd_fill_rect((uint16_t)x, (uint16_t)y, (uint16_t)w, (uint16_t)h, color);
}

void gfx_outline_rect(int x, int y, int w, int h, uint16_t color) {
    gfx_rect(x, y, w, 1, color);
    gfx_rect(x, y + h - 1, w, 1, color);
    gfx_rect(x, y, 1, h, color);
    gfx_rect(x + w - 1, y, 1, h, color);
}

void gfx_round_rect(int x, int y, int w, int h, int r, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    if (r <= 0) { gfx_rect(x, y, w, h, color); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    gfx_rect(x, y + r, w, h - 2 * r, color);
    for (int dy = 0; dy < r; dy++) {
        int yy = r - 1 - dy;
        int dx = (int)isqrt_u32((uint32_t)(r * r - yy * yy));
        int inset = r - dx;
        int span = w - 2 * inset;
        if (span > 0) {
            gfx_rect(x + inset, y + dy, span, 1, color);
            gfx_rect(x + inset, y + h - 1 - dy, span, 1, color);
        }
    }
}

void gfx_fill_circle(int cx, int cy, int r, uint16_t color) {
    if (r <= 0) return;
    if (g_use_strip) {
        int ay = cy + g_off_y;
        if (ay + r < g_strip_y || ay - r >= g_strip_y + GFX_STRIP_H) return;
    }
    for (int dy = -r; dy <= r; dy++) {
        int dx = (int)isqrt_u32((uint32_t)(r * r - dy * dy));
        gfx_rect(cx - dx, cy + dy, dx * 2 + 1, 1, color);
    }
}

void gfx_ring(int cx, int cy, int r_out, int r_in, uint16_t color) {
    if (g_use_strip) {
        int ay = cy + g_off_y;
        if (ay + r_out < g_strip_y || ay - r_out >= g_strip_y + GFX_STRIP_H) return;
    }
    int ro2 = r_out * r_out;
    int ri2 = r_in * r_in;
    for (int dy = -r_out; dy <= r_out; dy++) {
        int y2 = dy * dy;
        int xo = (int)isqrt_u32((uint32_t)(ro2 - y2));
        if (y2 >= ri2) {
            gfx_rect(cx - xo, cy + dy, xo * 2 + 1, 1, color);
        } else {
            int xi = (int)isqrt_u32((uint32_t)(ri2 - y2));
            int w = xo - xi + 1;
            if (w > 0) {
                gfx_rect(cx - xo, cy + dy, w, 1, color);
                gfx_rect(cx + xi, cy + dy, w, 1, color);
            }
        }
    }
}

static const uint16_t sin90_q10[91] = {
    0,18,36,54,71,89,107,125,143,160,178,195,213,230,248,265,282,299,316,333,
    350,367,384,400,416,433,449,465,481,496,512,527,543,558,573,587,602,616,630,644,
    658,672,685,698,711,724,737,749,761,773,784,796,807,818,828,839,849,859,868,878,
    887,896,904,912,920,928,935,942,949,955,962,968,973,979,984,989,994,998,1002,1005,
    1009,1011,1014,1016,1018,1020,1021,1022,1023,1024,1024
};

int gfx_sin_q10(int deg) {
    deg %= 360;
    if (deg < 0) deg += 360;
    if (deg <= 90) return sin90_q10[deg];
    if (deg <= 180) return sin90_q10[180 - deg];
    if (deg <= 270) return -(int)sin90_q10[deg - 180];
    return -(int)sin90_q10[360 - deg];
}

int gfx_cos_q10(int deg) {
    return gfx_sin_q10(deg + 90);
}

void gfx_arc_progress(int cx, int cy, int r_out, int r_in, uint8_t pct, uint16_t fg, uint16_t bg) {
    if (pct > 100) pct = 100;
    gfx_ring(cx, cy, r_out, r_in, bg);
    int max_deg = ((int)pct * 360) / 100;
    int r_mid = (r_out + r_in) / 2;
    int dot_r = (r_out - r_in) / 2;
    if (dot_r < 1) dot_r = 1;
    for (int a = 0; a <= max_deg; a += 4) {
        int px = cx + (r_mid * gfx_sin_q10(a)) / 1024;
        int py = cy - (r_mid * gfx_cos_q10(a)) / 1024;
        gfx_fill_circle(px, py, dot_r, fg);
    }
}

void gfx_line(int x0, int y0, int x1, int y1, uint16_t color, int thick) {
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    int half = thick / 2;
    for (;;) {
        if (thick <= 1) gfx_pixel(x0, y0, color);
        else gfx_rect(x0 - half, y0 - half, thick, thick, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

int gfx_text_width(const char *s, int scale) {
    int len = 0;
    while (s && s[len]) len++;
    if (len == 0) return 0;
    return len * 6 * scale - scale;
}

void gfx_char(int x, int y, char c, uint16_t fg, uint16_t bg, int scale) {
    if (c < 0x20 || c > 0x7E) c = '?';
    const uint8_t *glyph = font5x7[(int)c - 0x20];
    if (g_fb) {
        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1U << row)) {
                    gfx_rect(x + col * scale, y + row * scale, scale, scale, fg);
                } else if (bg != C_TRANS) {
                    gfx_rect(x + col * scale, y + row * scale, scale, scale, bg);
                }
            }
        }
        if (bg != C_TRANS) gfx_rect(x + 5 * scale, y, scale, 7 * scale, bg);
        return;
    }
    if (g_use_strip) {
        int ay = y + g_off_y;
        int ch = 7 * scale;
        if (ay + ch <= g_strip_y || ay >= g_strip_y + GFX_STRIP_H) return;
        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1U << row)) {
                    gfx_rect(x + col * scale, y + row * scale, scale, scale, fg);
                } else if (bg != C_TRANS) {
                    gfx_rect(x + col * scale, y + row * scale, scale, scale, bg);
                }
            }
        }
        if (bg != C_TRANS) gfx_rect(x + 5 * scale, y, scale, ch, bg);
        return;
    }
    if (bg != C_TRANS && scale <= 4) {
        uint16_t buf[24 * 32];
        int cw = 6 * scale;
        int ch = 7 * scale;
        if (x >= 0 && y >= 0 && x + cw <= LCD_WIDTH && y + ch <= LCD_HEIGHT) {
            for (int r = 0; r < ch; r++) {
                int gr = r / scale;
                uint16_t *row = &buf[r * cw];
                for (int col = 0; col < 5; col++) {
                    uint16_t px = ((glyph[col] >> gr) & 1U) ? fg : bg;
                    for (int s = 0; s < scale; s++) row[col * scale + s] = px;
                }
                for (int s = 0; s < scale; s++) row[5 * scale + s] = bg;
            }
            lcd_blit_rgb565((uint16_t)x, (uint16_t)y, (uint16_t)cw, (uint16_t)ch, buf);
            return;
        }
    }
    for (int col = 0; col < 5; col++) {
        uint8_t bits = glyph[col];
        for (int row = 0; row < 7; row++) {
            if (bits & (1U << row)) {
                gfx_rect(x + col * scale, y + row * scale, scale, scale, fg);
            } else if (bg != C_TRANS) {
                gfx_rect(x + col * scale, y + row * scale, scale, scale, bg);
            }
        }
    }
    if (bg != C_TRANS) {
        gfx_rect(x + 5 * scale, y, scale, 7 * scale, bg);
    }
}

void gfx_text(int x, int y, const char *s, uint16_t fg, uint16_t bg, int scale) {
    if (!s) return;
    while (*s) {
        gfx_char(x, y, *s++, fg, bg, scale);
        x += 6 * scale;
    }
}

void gfx_text_center(int cx, int y, const char *s, uint16_t fg, uint16_t bg, int scale) {
    int w = gfx_text_width(s, scale);
    gfx_text(cx - w / 2, y, s, fg, bg, scale);
}

void gfx_big_digit(int x, int y, int digit, uint16_t fg, uint16_t bg, int w, int h, int t) {
    static const uint8_t segs[10] = {
        0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
    };
    if ((g_fb || !g_use_strip) && bg != C_TRANS) gfx_rect(x, y, w, h, bg);
    if (digit < 0 || digit > 9) return;
    uint8_t m = segs[digit];
    int hh = (h - 3 * t) / 2;
    int r = t / 2;
    int hw = w - 2 * r;
    if (hw < 2) hw = 2;

    if (m & 0x01U) gfx_round_rect(x + r, y, hw, t, r, fg);
    if (m & 0x40U) gfx_round_rect(x + r, y + t + hh, hw, t, r, fg);
    if (m & 0x08U) gfx_round_rect(x + r, y + h - t, hw, t, r, fg);
    if (m & 0x20U) gfx_round_rect(x, y + t / 2, t, hh + t, r, fg);
    if (m & 0x02U) gfx_round_rect(x + w - t, y + t / 2, t, hh + t, r, fg);
    if (m & 0x10U) gfx_round_rect(x, y + t + hh + t / 2, t, hh + t, r, fg);
    if (m & 0x04U) gfx_round_rect(x + w - t, y + t + hh + t / 2, t, hh + t, r, fg);
}

void gfx_big_colon(int x, int y, uint16_t fg, uint16_t bg, int h, int t) {
    if ((g_fb || !g_use_strip) && bg != C_TRANS) gfx_rect(x, y, t + 2, h, bg);
    int r = t / 2;
    if (r < 2) r = 2;
    gfx_fill_circle(x + t / 2 + 1, y + h / 3, r, fg);
    gfx_fill_circle(x + t / 2 + 1, y + (2 * h) / 3, r, fg);
}
