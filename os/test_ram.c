#include "hal/mt6261_regs.h"
#include "hal/lcd_gc9305.h"
#include "hal/touch_cst.h"
#include "hal/pmu_key.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int unknown[4];
    int (*recv8)(void);
    int (*send8)(int val, int a);
    int (*recv16)(void);
    int (*send16)(int val, int a);
    int (*recv32)(void);
    int (*send32)(int val, int a);
    int (*recv_buf)(void *buf, int size, int with_checksum);
    int (*send_buf)(void *buf, int size, int unused);
} usbio_t;

static usbio_t *find_usbio(void) {
    volatile uint32_t *addr = (uint32_t *)0xFFF00000UL;
    volatile uint32_t *end = addr + 0x10000 / 4;
    for (; addr < end; addr++) {
        uint32_t a0 = addr[0];
        uint32_t a1 = addr[1];
        if ((a0 >> 16) == 0xFFF0 && (a1 - a0) == 48U && ((uint32_t)addr - a1) == sizeof(usbio_t)) {
            return (usbio_t *)a1;
        }
    }
    return NULL;
}

static void usb_puts(usbio_t *io, const char *s) {
    if (!io || !s) return;
    int len = 0;
    while (s[len]) len++;
    if (len > 0) io->send_buf((void *)s, len, 0);
}

static void usb_put_hex16(usbio_t *io, uint16_t v) {
    static const char hex[] = "0123456789ABCDEF";
    char s[5] = { hex[(v >> 12) & 0xF], hex[(v >> 8) & 0xF], hex[(v >> 4) & 0xF], hex[v & 0xF], 0 };
    usb_puts(io, s);
}

static void usb_put_dec(usbio_t *io, uint32_t v) {
    char buf[12];
    int i = 0;
    if (v == 0) { usb_puts(io, "0"); return; }
    while (v > 0) { buf[i++] = '0' + (v % 10); v /= 10; }
    for (int j = 0; j < i / 2; j++) { char t = buf[j]; buf[j] = buf[i - 1 - j]; buf[i - 1 - j] = t; }
    buf[i] = 0;
    usb_puts(io, buf);
}

void ram_main(void) {
    pmu_init();
    usbio_t *io = find_usbio();
    usb_puts(io, "HAL_TEST: start\n");

    rtc_init();
    rtc_datetime_t dt;
    rtc_get(&dt);
    uint16_t raw = pmu_read_vbat_raw();
    uint16_t mv = pmu_get_vbat_mv();
    usb_puts(io, "RTC ");
    usb_put_dec(io, dt.hour); usb_puts(io, ":");
    usb_put_dec(io, dt.min); usb_puts(io, ":");
    usb_put_dec(io, dt.sec);
    usb_puts(io, " VBAT_RAW="); usb_put_dec(io, raw);
    usb_puts(io, " MV="); usb_put_dec(io, mv);
    usb_puts(io, " PCT="); usb_put_dec(io, pmu_vbat_percent(mv));
    usb_puts(io, "\n");

    lcd_init();
    usb_puts(io, "HW="); usb_put_hex16(io, (uint16_t)lcd_read_id()); usb_puts(io, "\n");
    lcd_backlight(1, 6);

    /* Dark OLED screen + corner color markers (MADCTL = 0xD0) */
    lcd_fill_rect(0, 0, 240, 240, 0x0000);
    lcd_fill_rect(10, 10, 44, 44, 0xF800);    /* Top-Left: RED */
    lcd_fill_rect(186, 10, 44, 44, 0x07E0);   /* Top-Right: GREEN */
    lcd_fill_rect(10, 186, 44, 44, 0x001F);   /* Bottom-Left: BLUE */
    lcd_fill_rect(186, 186, 44, 44, 0xFD20);  /* Bottom-Right: ORANGE */
    for (int r = 0; r < 22; r++) {
        lcd_fill_rect((uint16_t)(120 - r), (uint16_t)(82 + r), (uint16_t)(r * 2 + 1), 1, 0x07FF);
    }
    lcd_fill_rect(115, 104, 10, 44, 0x07FF);  /* Center Up Arrow */
    usb_puts(io, "LCD: drawn\n");

    int tok = touch_init();
    usb_puts(io, tok ? "TOUCH: OK\n" : "TOUCH: FAIL\n");

    int prev_key = pwrkey_is_pressed();
    for (int tick = 0; tick < 650; tick++) {
        touch_point_t pt;
        if (touch_read(&pt) && pt.points > 0 && pt.x < 240 && pt.y < 240) {
            uint16_t px = (pt.x >= 4) ? (pt.x - 4) : 0;
            uint16_t py = (pt.y >= 4) ? (pt.y - 4) : 0;
            lcd_fill_rect(px, py, 8, 8, 0xFFE0);
            usb_puts(io, "T ");
            usb_put_dec(io, pt.x); usb_puts(io, " ");
            usb_put_dec(io, pt.y); usb_puts(io, "\n");
        }
        int key = pwrkey_is_pressed();
        if (key != prev_key) {
            prev_key = key;
            usb_puts(io, key ? "KEY=DOWN\n" : "KEY=UP\n");
            lcd_fill_rect(186, 186, 44, 44, key ? 0xFFFF : 0xFD20);
        }
        if (tick == 120) {
            lcd_backlight(1, 1);
            usb_puts(io, "BL=1\n");
        } else if (tick == 160) {
            lcd_backlight(1, 6);
            usb_puts(io, "BL=6\n");
        }
        delay_ms(20);
    }
    usb_puts(io, "HAL_TEST: done\n");
    for (;;) { delay_ms(100); }
}
