#include "lcd_gc9305.h"
#include "mt6261_regs.h"

/* Extracted from V7K firmware (0x0604a8 & 0x06402e & 0x05ad48):
 * - LCDIF base: 0xA0450000
 * - SIF0 3-wire + HW_CS + SIZE8B
 * - Reset pin: GPIO41 (0x0CB8B9 = 0xA9) + LCDIF_RSTB (GPIO45)
 * - GC9305F MADCTL=0x98, PIXFMT=0x05 (RGB565), Y offset=+80
 */

static inline void lcd_wait_idle(void) {
    for (uint32_t t = 0; (LCDIF_STA & 1U) && t < 200000U; t++) {}
}

static void lcd_cmd(uint8_t cmd) {
    lcd_wait_idle();
    LCDIF_SIF_CON &= ~0x7U;
    LCDIF_SCMD0 = cmd;
}

static void lcd_dat(uint8_t dat) {
    lcd_wait_idle();
    LCDIF_SIF_CON &= ~0x7U;
    LCDIF_SDAT0 = dat;
}

static void lcd_cmd_data(uint8_t cmd, const uint8_t *data, uint32_t len) {
    lcd_cmd(cmd);
    for (uint32_t i = 0; i < len; i++) {
        lcd_dat(data[i]);
    }
}

void lcd_backlight(int on, uint8_t level_0_to_6) {
    static const uint8_t levels[7] = {0, 1, 2, 3, 6, 7, 7};
    ACFG_CLK_CON_CLR = 0xFFFFU; /* enable PMU_F26M & analog clocks */
    if (!on) {
        ISINK0_CON0 = 0;
        ISINK1_CON0 = 0;
        KPLED_CON0 = 0;
        return;
    }
    if (level_0_to_6 > 6) level_0_to_6 = 6;
    uint16_t v = ((uint16_t)levels[level_0_to_6] << 4) | (1U << 0) | (1U << 3);
    if (level_0_to_6 == 6) v |= (1U << 8); /* double current */
    ISINKS_CON0 = 1U; /* SINK mode */
    REG16(PMU_BASE + 0x0C04) = 0;
    REG16(PMU_BASE + 0x0C14) = 0;
    REG16(PMU_BASE + 0x0C24) = 0;
    ISINK0_CON0 = v;
    ISINK1_CON0 = v;
    KPLED_CON0 = 0x0003U; /* KPLED sink enable in case routed to KPLED */
}

uint32_t lcd_read_id(void) {
    /* Exact sequence from V7K 0x10061a16: hold GPIO46 (LSCE_B0) low manually */
    LCDIF_SIF0_TIMING |= 0x50U;
    gpio_set_mode(46, 0);
    gpio_dir_out(46);
    gpio_write(46, 0);
    delay_us(50);

    lcd_cmd(0x04);
    lcd_wait_idle();
    LCDIF_SIF_CON = (LCDIF_SIF_CON & ~0x7U) | 1U; /* SIZE9B for dummy read */
    delay_us(10);
    volatile uint8_t d0 = (uint8_t)LCDIF_SDAT0;
    (void)d0;
    lcd_wait_idle();
    delay_us(10);
    LCDIF_SIF_CON &= ~0x7U; /* SIZE8B */
    delay_us(10);
    uint8_t b1 = (uint8_t)LCDIF_SDAT0;
    lcd_wait_idle();
    delay_us(10);
    uint8_t b2 = (uint8_t)LCDIF_SDAT0;
    lcd_wait_idle();
    delay_us(10);

    gpio_write(46, 1);
    gpio_set_mode(46, 1); /* restore LSCE_B0 */
    LCDIF_SIF0_TIMING &= ~0x70U;
    return ((uint32_t)b1 << 8) | b2;
}

void lcd_init(void) {
    /* Power up VSIM2 (GPIO41 LCD_RST domain) & VMC 1.8V + MMSYS/AP clocks */
    REG16(PMU_BASE + 0x0198) |= 0x0002U; /* VSIM2_GPLDO_EN */
    REG16(PMU_BASE + 0x0190) = 0x0011U;  /* VSIM2 2.8V */
    REG16(PMU_BASE + 0x01C0) = 0x0803U;  /* VMC 1.8V + ON_SEL + SS_BYPASS */
    delay_ms(5);

    REG32(0xA0400318) = 0xFFFFFFFFUL;    /* MMSYS CG_CLR0 */
    REG32(0xA0400320) = 0xFFFFFFFFUL;    /* MMSYS CG_CLR1 */
    CNFG_PDN_CON0_CLR = 0xFFFFU;
    CNFG_PDN_CON1_CLR = 0xFFFFU;
    CNFG_PDN_CON2_CLR = 0xFFFFU;
    REG32(GPIO_BASE + 0x0810) = (REG32(GPIO_BASE + 0x0810) & ~(3UL << 22)) | (2UL << 22);

    /* Use 52 MHz (MPLL/5) when MPLL is active, else 13 MHz fallback */
    if (PLL_MPLL_CON0 & 1U) {
        PLL_CLK_CONDH = (PLL_CLK_CONDH & ~(7UL << 4)) | (1UL << 4);
    } else {
        PLL_CLK_CONDH = (PLL_CLK_CONDH & ~(7UL << 4)) | (5UL << 4);
    }

    /* Exact V7K pinmux: G45=0 (IO), G46=1 (LSCE_B0), G47=1 (LSCK0), G48=1 (LSDA0), G49=1 (LSA0DA0), G41=0 (RST) */
    gpio_set_mode(45, 0);
    gpio_dir_in(45);
    gpio_set_mode(46, 1);
    gpio_set_mode(47, 1);
    gpio_set_mode(48, 1);
    gpio_set_mode(49, 1);
    GPIO_IES1_SET = (1UL << (48 - 32)) | (1UL << (49 - 32)); /* enable input buffer on LSDA0/LSA0DA0 */
    gpio_set_mode(41, 0);
    gpio_dir_out(41);

    LCDIF_INTEN = 0;
    LCDIF_START = 1;
    LCDIF_START = 0;

    /* Reset via GPIO41 */
    gpio_write(41, 1);
    delay_ms(50);
    gpio_write(41, 0);
    delay_ms(20);
    gpio_write(41, 1);
    delay_ms(120);

    /* Configure SIF0: 3-wire, HW CS, 8-bit */
    LCDIF_SIF_PIX_CON &= ~0xC0U;
    LCDIF_SIF0_TIMING = (0U << 0) | (0U << 4) | (7U << 8) | (7U << 12) | (0U << 16) | (0U << 20);
    LCDIF_SIF_CON = (1U << 3) | (1U << 24); /* 3WIRE | HW_CS | SIZE8B */

    /* Exact GC9305F init sequence from V7K firmware */
    lcd_cmd(0xFE);
    lcd_cmd(0xEF);

    static const uint8_t madctl[] = {0xD0}; /* ST7789V 0x8552 exact V7K init: MY=1, MX=1, ML=1, RGB=0 */
    static const uint8_t pixfmt[] = {0x05};
    static const uint8_t c_a4[] = {0x44, 0x44};
    static const uint8_t c_a5[] = {0x42, 0x42};
    static const uint8_t c_aa[] = {0x88, 0x88};
    static const uint8_t c_e8[] = {0x11, 0x0B};
    static const uint8_t c_e3[] = {0x01, 0x10};
    static const uint8_t c_ff[] = {0x61};
    static const uint8_t c_ac[] = {0x00};
    static const uint8_t c_af[] = {0x67};
    static const uint8_t c_a6[] = {0x19, 0x19};
    static const uint8_t c_a7[] = {0x0C, 0x0C};
    static const uint8_t c_a8[] = {0x26, 0x26};
    static const uint8_t c_a9[] = {0x0C, 0x0C};
    static const uint8_t c_f0[] = {0x02, 0x00, 0x00, 0x32, 0x37, 0x00};
    static const uint8_t c_f1[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x10};
    static const uint8_t c_f2[] = {0x00, 0x00, 0x48, 0x04, 0x04, 0x5A};
    static const uint8_t c_f3[] = {0x10, 0x08, 0x3D, 0x03, 0x03, 0x54};
    static const uint8_t c_f4[] = {0x08, 0x1D, 0x1F, 0x34, 0x3C, 0x0F};
    static const uint8_t c_f5[] = {0x05, 0x1E, 0x1C, 0x2F, 0x32, 0x0F};
    static const uint8_t c_e9[] = {0x00}; /* 1-lane SPI for direct LCDIF_SDAT0 */

    lcd_cmd_data(0x36, madctl, sizeof(madctl));
    lcd_cmd_data(0x3A, pixfmt, sizeof(pixfmt));
    lcd_cmd_data(0xA4, c_a4, sizeof(c_a4));
    lcd_cmd_data(0xA5, c_a5, sizeof(c_a5));
    lcd_cmd_data(0xAA, c_aa, sizeof(c_aa));
    lcd_cmd_data(0xE8, c_e8, sizeof(c_e8));
    lcd_cmd_data(0xE3, c_e3, sizeof(c_e3));
    lcd_cmd_data(0xFF, c_ff, sizeof(c_ff));
    lcd_cmd_data(0xAC, c_ac, sizeof(c_ac));
    lcd_cmd_data(0xAF, c_af, sizeof(c_af));
    lcd_cmd_data(0xA6, c_a6, sizeof(c_a6));
    lcd_cmd_data(0xA7, c_a7, sizeof(c_a7));
    lcd_cmd_data(0xA8, c_a8, sizeof(c_a8));
    lcd_cmd_data(0xA9, c_a9, sizeof(c_a9));
    lcd_cmd_data(0xF0, c_f0, sizeof(c_f0));
    lcd_cmd_data(0xF1, c_f1, sizeof(c_f1));
    lcd_cmd_data(0xF2, c_f2, sizeof(c_f2));
    lcd_cmd_data(0xF3, c_f3, sizeof(c_f3));
    lcd_cmd_data(0xF4, c_f4, sizeof(c_f4));
    lcd_cmd_data(0xF5, c_f5, sizeof(c_f5));
    lcd_cmd_data(0xE9, c_e9, sizeof(c_e9));

    lcd_cmd(0x21); /* Inversion ON */
    lcd_cmd(0x11); /* Sleep OUT */
    delay_ms(120);
    lcd_cmd(0x29); /* Display ON */
    delay_ms(20);
}

void lcd_sleep(int enter_sleep) {
    if (enter_sleep) {
        lcd_cmd(0x28); /* Display OFF */
        delay_ms(10);
        lcd_cmd(0x10); /* Sleep IN */
    } else {
        lcd_cmd(0x11); /* Sleep OUT */
        delay_ms(120);
        lcd_cmd(0x29); /* Display ON */
    }
}

void lcd_set_window(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2) {
    uint16_t ry1 = y1 + LCD_Y_OFS;
    uint16_t ry2 = y2 + LCD_Y_OFS;
    uint8_t caset[4] = { (uint8_t)(x1 >> 8), (uint8_t)x1, (uint8_t)(x2 >> 8), (uint8_t)x2 };
    uint8_t raset[4] = { (uint8_t)(ry1 >> 8), (uint8_t)ry1, (uint8_t)(ry2 >> 8), (uint8_t)ry2 };
    lcd_cmd_data(0x2A, caset, 4);
    lcd_cmd_data(0x2B, raset, 4);
    lcd_cmd(0x2C);
}

void lcd_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
    if (!w || !h || x >= LCD_WIDTH || y >= LCD_HEIGHT) return;
    if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;

    lcd_set_window(x, y, x + w - 1, y + h - 1);
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFF);
    uint32_t total = (uint32_t)w * h;
    LCDIF_SIF_CON &= ~0x7U;
    for (uint32_t i = 0; i < total; i++) {
        while (LCDIF_STA & 1U) {}
        LCDIF_SDAT0 = hi;
        while (LCDIF_STA & 1U) {}
        LCDIF_SDAT0 = lo;
    }
}

void lcd_blit_rgb565(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *pixels) {
    if (!w || !h || !pixels || x >= LCD_WIDTH || y >= LCD_HEIGHT) return;
    if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;

    lcd_set_window(x, y, x + w - 1, y + h - 1);
    uint32_t total = (uint32_t)w * h;
    LCDIF_SIF_CON &= ~0x7U;
    for (uint32_t i = 0; i < total; i++) {
        uint16_t c = pixels[i];
        while (LCDIF_STA & 1U) {}
        LCDIF_SDAT0 = (uint8_t)(c >> 8);
        while (LCDIF_STA & 1U) {}
        LCDIF_SDAT0 = (uint8_t)(c & 0xFF);
    }
}

static uint32_t setup_layer(uint32_t idx, const uint16_t *fb, int ox, int oy) {
    if (!fb || ox >= LCD_WIDTH || oy >= LCD_HEIGHT || ox <= -LCD_WIDTH || oy <= -LCD_HEIGHT) {
        return 0;
    }
    int src_x = 0, src_y = 0;
    int dst_x = ox, dst_y = oy;
    int w = LCD_WIDTH, h = LCD_HEIGHT;
    if (dst_x < 0) { src_x = -dst_x; w += dst_x; dst_x = 0; }
    if (dst_y < 0) { src_y = -dst_y; h += dst_y; dst_y = 0; }
    if (dst_x + w > LCD_WIDTH) w = LCD_WIDTH - dst_x;
    if (dst_y + h > LCD_HEIGHT) h = LCD_HEIGHT - dst_y;
    if (w <= 0 || h <= 0) return 0;

    LCDIF_LCON(idx) = (1UL << 20); /* LCF_RGB565 */
    LCDIF_LKEY(idx) = 0;
    LCDIF_LOFFS(idx) = ((uint32_t)dst_y << 16) | (uint32_t)dst_x;
    LCDIF_LADD(idx) = (uint32_t)(fb + src_y * LCD_WIDTH + src_x);
    LCDIF_LSIZE(idx) = ((uint32_t)h << 16) | (uint32_t)w;
    LCDIF_LSCRL(idx) = 0;
    LCDIF_LMOFS(idx) = 0;
    LCDIF_LPITCH(idx) = LCD_WIDTH * 2U;
    return (1UL << (31U - idx)); /* L0EN=bit31, L1EN=bit30 */
}

void lcd_dma_composite(const uint16_t *fb0, int ox0, int oy0,
                       const uint16_t *fb1, int ox1, int oy1) {
    lcd_set_window(0, 0, LCD_WIDTH - 1, LCD_HEIGHT - 1);
    lcd_wait_idle();

    /* Flush CPU D-cache so LCDIF GMC DMA reads latest PSRAM pixels */
    CACHE_OP = (0x09UL << 1) | 1UL;

    LCDIF_SIF_CON &= ~0x7U; /* SIZE8B for 3-wire 1-lane SIF0 */
    LCDIF_GMCCON = 4U;      /* 64-byte burst */
    LCDIF_ULTRA_CTRL = 3U;  /* DBI + GMC ultra priority */
    LCDIF_WROICADD = 0x80UL; /* LCDIF_CSIF0 */
    LCDIF_WROIDADD = 0x90UL; /* LCDIF_DSIF0 */
    LCDIF_WROIOFS = 0;
    LCDIF_WROISIZE = ((uint32_t)LCD_HEIGHT << 16) | LCD_WIDTH;
    LCDIF_WROI_BGCLR = 0;

    uint32_t lmask = setup_layer(0, fb0, ox0, oy0) | setup_layer(1, fb1, ox1, oy1);
    LCDIF_WROICON = 0x00000010UL | lmask; /* RGB565 | ITF_8B | active layers */

    (void)LCDIF_INTSTA;
    LCDIF_START = 0;
    LCDIF_START = 0x8000U; /* LCDIF_RUN */
    uint32_t t = 0;
    while (((LCDIF_START & 0x8000U) || (LCDIF_STA & 1U)) && t < 500000U) t++;
    LCDIF_START = 0;
    (void)LCDIF_INTSTA;
    if (t >= 500000U && fb0 && !fb1) {
        lcd_blit_rgb565(0, 0, LCD_WIDTH, LCD_HEIGHT, fb0);
    }
}
