#include "watchos.h"
#include "gfx.h"
#include "hal/mt6261_regs.h"
#include "hal/lcd_gc9305.h"
#include "hal/touch_cst.h"
#include "hal/pmu_key.h"

#define FACE_COUNT 3U

typedef struct {
    int x, y, w, h;
} rect_t;

typedef struct {
    watch_screen_t scr;
    uint8_t dirty;
    uint8_t face_idx;
    uint8_t brightness; /* 1..6 */
    uint8_t sleep_sec;  /* 15, 30, 60 */
    uint8_t sleeping;
    uint32_t last_activity_ms;
    uint32_t last_tick_us;

    /* Cached clock & battery */
    rtc_datetime_t now;
    int8_t prev_sec;
    int8_t prev_min;
    int8_t prev_hour;
    int8_t prev_a_hour;
    int8_t prev_a_min;
    int8_t prev_a_sec;
    uint8_t bat_pct;
    uint16_t bat_mv;
    uint32_t next_bat_ms;

    /* Touch tracker */
    uint8_t touch_down;
    uint8_t touch_miss;
    int16_t down_x, down_y;
    int16_t cur_x, cur_y;

    /* Power button */
    uint8_t key_was_down;
    uint32_t key_down_ms;

    /* Stopwatch */
    uint8_t sw_running;
    uint32_t sw_ms;
    uint32_t sw_lap_ms;
    uint32_t sw_last_draw_ds;

    /* Timer */
    uint8_t tm_running;
    uint8_t tm_alarm;
    uint32_t tm_total_ms;
    uint32_t tm_rem_ms;
    int32_t tm_last_draw_s;

    /* Flashlight */
    uint8_t flash_strobe;
    uint8_t flash_phase;
    uint32_t flash_ms;

    /* Calculator */
    int32_t calc_val;
    int32_t calc_acc;
    char calc_op;
    uint8_t calc_new_num;
    uint8_t calc_err;

    /* Clock editor */
    rtc_datetime_t edit_dt;

    /* Settings & Double-buffered PSRAM compositor */
    uint8_t usbdl_confirm;
    uint8_t has_psram;
    uint8_t fb_idx;
    int8_t anim_dx;
    int8_t anim_dy;
} os_state_t;

static uint16_t *fb_ptr(uint8_t idx) {
    return (uint16_t *)(idx ? 0x00140000UL : 0x00100000UL);
}

static os_state_t g_os;

static int pt_in(int x, int y, int rx, int ry, int rw, int rh) {
    return (x >= rx && x < rx + rw && y >= ry && y < ry + rh);
}

static void fmt2(char *out, uint32_t v) {
    v %= 100U;
    out[0] = (char)('0' + (v / 10U));
    out[1] = (char)('0' + (v % 10U));
    out[2] = '\0';
}

static void fmt_int(char *out, int32_t v) {
    char tmp[14];
    int n = 0;
    uint32_t uv;
    if (v < 0) {
        *out++ = '-';
        uv = (uint32_t)(-v);
    } else {
        uv = (uint32_t)v;
    }
    if (uv == 0) {
        *out++ = '0';
        *out = '\0';
        return;
    }
    while (uv > 0 && n < 12) {
        tmp[n++] = (char)('0' + (uv % 10U));
        uv /= 10U;
    }
    while (n > 0) *out++ = tmp[--n];
    *out = '\0';
}

static void fmt_mmss_ds(char *out, uint32_t ms) {
    uint32_t tot_s = ms / 1000U;
    uint32_t m = (tot_s / 60U) % 100U;
    uint32_t s = tot_s % 60U;
    uint32_t ds = (ms % 1000U) / 100U;
    fmt2(out, m);
    out[2] = ':';
    fmt2(out + 3, s);
    out[5] = '.';
    out[6] = (char)('0' + ds);
    out[7] = '\0';
}

static void fmt_mmss(char *out, uint32_t ms) {
    uint32_t tot_s = (ms + 999U) / 1000U;
    if (ms == 0) tot_s = 0;
    uint32_t m = (tot_s / 60U) % 100U;
    uint32_t s = tot_s % 60U;
    fmt2(out, m);
    out[2] = ':';
    fmt2(out + 3, s);
    out[5] = '\0';
}

static void draw_header(const char *title, uint16_t accent) {
    char hm[6];
    gfx_rect(0, 0, LCD_WIDTH, 28, C_BLACK);
    gfx_round_rect(8, 4, 44, 20, 10, C_PILL);
    gfx_text(17, 7, "<", accent, C_PILL, 2);
    gfx_text(60, 7, title, C_WHITE, C_BLACK, 2);
    fmt2(hm, g_os.now.hour);
    hm[2] = ':';
    fmt2(hm + 3, g_os.now.min);
    gfx_text(174, 7, hm, C_MUTED, C_BLACK, 2);
}

static void refresh_battery(void) {
    pmu_charger_tick();
    g_os.bat_mv = pmu_get_vbat_mv();
    g_os.bat_pct = pmu_vbat_percent(g_os.bat_mv);
}

static void fmt_pct(char *out, uint8_t pct) {
    if (pct >= 100U) {
        out[0] = '1'; out[1] = '0'; out[2] = '0'; out[3] = '%'; out[4] = '\0';
    } else {
        fmt2(out, pct);
        out[2] = '%'; out[3] = '\0';
    }
}

static void draw_battery_pill(int x, int y, uint16_t bg) {
    char s[6];
    fmt_pct(s, g_os.bat_pct);
    int chg = pmu_is_charging();
    uint16_t c = chg ? C_ORANGE : ((g_os.bat_pct <= 20) ? C_RED : C_GREEN);
    gfx_round_rect(x, y, 68, 22, 11, C_CARD);
    gfx_fill_circle(x + 11, y + 11, 4, c);
    gfx_text(x + 19, y + 4, s, chg ? C_ORANGE : C_WHITE, C_CARD, 2);
    (void)bg;
}

/* ---------- Watchfaces ---------- */

static const char *dow_name(uint8_t dow) {
    static const char *names[8] = {"???", "DU", "SE", "CH", "PA", "JU", "SH", "YA"};
    return (dow >= 1 && dow <= 7) ? names[dow] : "??";
}

static const char *mon_name(uint8_t m) {
    static const char *names[13] = {
        "???", "YAN", "FEV", "MAR", "APR", "MAY", "IYN",
        "IYL", "AVG", "SEN", "OKT", "NOY", "DEK"
    };
    return (m >= 1 && m <= 12) ? names[m] : "???";
}

static void draw_face_modular(int full) {
    if (full) {
        gfx_clear(C_BLACK);
        /* Top Date + Battery */
        char date_s[16];
        const char *dn = dow_name(g_os.now.dow);
        const char *mn = mon_name(g_os.now.month);
        date_s[0] = dn[0]; date_s[1] = dn[1]; date_s[2] = ' ';
        fmt2(date_s + 3, g_os.now.day);
        date_s[5] = ' ';
        date_s[6] = mn[0]; date_s[7] = mn[1]; date_s[8] = mn[2]; date_s[9] = '\0';
        gfx_text(14, 15, date_s, C_ORANGE, C_BLACK, 2);
        draw_battery_pill(160, 11, C_BLACK);

        /* Subtle watch complication row */
        gfx_round_rect(14, 130, 140, 24, 12, C_CARD);
        gfx_fill_circle(27, 142, 6, C_GREEN);
        gfx_text(40, 138, "APPLE WATCHOS", C_MUTED, C_CARD, 1);

        /* Bottom 3 circular shortcut complications */
        gfx_fill_circle(44, 196, 26, C_CARD);
        gfx_ring(44, 196, 14, 11, C_ORANGE);
        gfx_line(44, 196, 44, 187, C_ORANGE, 2);
        gfx_line(44, 196, 51, 196, C_ORANGE, 2);

        gfx_fill_circle(120, 196, 26, C_BLUE);
        for (int r = -1; r <= 1; r++) {
            for (int c = -1; c <= 1; c++) {
                gfx_fill_circle(120 + c * 9, 196 + r * 9, 3, C_WHITE);
            }
        }

        gfx_fill_circle(196, 196, 26, C_CARD);
        gfx_arc_progress(196, 196, 15, 11, 72, C_CYAN, C_PILL);
        gfx_text(190, 193, "T", C_WHITE, C_CARD, 1);

        g_os.prev_hour = -1;
        g_os.prev_min = -1;
        g_os.prev_sec = -1;
    }

    if (full || g_os.now.hour != g_os.prev_hour || g_os.now.min != g_os.prev_min) {
        gfx_big_digit(18, 52, g_os.now.hour / 10, C_WHITE, C_BLACK, 38, 66, 8);
        gfx_big_digit(62, 52, g_os.now.hour % 10, C_WHITE, C_BLACK, 38, 66, 8);
        gfx_big_colon(106, 52, C_ORANGE, C_BLACK, 66, 7);
        gfx_big_digit(122, 52, g_os.now.min / 10, C_WHITE, C_BLACK, 38, 66, 8);
        gfx_big_digit(166, 52, g_os.now.min % 10, C_WHITE, C_BLACK, 38, 66, 8);
        g_os.prev_hour = (int8_t)g_os.now.hour;
        g_os.prev_min = (int8_t)g_os.now.min;
    }

    if (full || g_os.now.sec != g_os.prev_sec) {
        char ss[4];
        ss[0] = ':';
        fmt2(ss + 1, g_os.now.sec);
        gfx_round_rect(164, 130, 62, 24, 12, C_CARD);
        gfx_text(177, 135, ss, C_ORANGE, C_CARD, 2);
        g_os.prev_sec = (int8_t)g_os.now.sec;
    }
}

static void draw_hand(int deg, int len, int thick, uint16_t color) {
    int x1 = 120 + (len * gfx_sin_q10(deg)) / 1024;
    int y1 = 120 - (len * gfx_cos_q10(deg)) / 1024;
    gfx_line(120, 120, x1, y1, color, thick);
}

static void draw_face_analog(int full) {
    if (full) {
        gfx_clear(C_BLACK);
        gfx_ring(120, 120, 112, 109, C_BORDER);
        for (int i = 0; i < 12; i++) {
            int deg = i * 30;
            int r0 = (i % 3 == 0) ? 94 : 99;
            int x0 = 120 + (r0 * gfx_sin_q10(deg)) / 1024;
            int y0 = 120 - (r0 * gfx_cos_q10(deg)) / 1024;
            int x1 = 120 + (106 * gfx_sin_q10(deg)) / 1024;
            int y1 = 120 - (106 * gfx_cos_q10(deg)) / 1024;
            gfx_line(x0, y0, x1, y1, (i % 3 == 0) ? C_ORANGE : C_MUTED, (i % 3 == 0) ? 3 : 2);
        }
        g_os.prev_a_hour = -1;
        g_os.prev_a_min = -1;
        g_os.prev_a_sec = -1;
    }

    if (full || g_os.now.sec != g_os.prev_a_sec) {
        if (!full && g_os.prev_a_hour >= 0) {
            int hdeg = ((g_os.prev_a_hour % 12) * 30) + (g_os.prev_a_min / 2);
            int mdeg = g_os.prev_a_min * 6;
            int sdeg = g_os.prev_a_sec * 6;
            draw_hand(hdeg, 50, 5, C_BLACK);
            draw_hand(mdeg, 78, 3, C_BLACK);
            draw_hand(sdeg, 86, 2, C_BLACK);
        }

        /* Static inner badges (redrawn cleanly under hands) */
        gfx_text_center(120, 48, "V7K CHRONO", C_MUTED, C_BLACK, 1);
        char ds[4]; fmt2(ds, g_os.now.day);
        gfx_round_rect(152, 109, 34, 22, 6, C_CARD);
        gfx_text(157, 113, ds, C_ORANGE, C_CARD, 2);

        char bs[6];
        fmt_pct(bs, g_os.bat_pct);
        gfx_round_rect(42, 109, 54, 22, 6, C_CARD);
        gfx_text(46, 113, bs, C_GREEN, C_CARD, 2);

        int nh = ((g_os.now.hour % 12) * 30) + (g_os.now.min / 2);
        int nm = g_os.now.min * 6;
        int ns = g_os.now.sec * 6;
        draw_hand(nh, 50, 5, C_WHITE);
        draw_hand(nm, 78, 3, C_WHITE);
        draw_hand(ns, 86, 2, C_ORANGE);
        gfx_fill_circle(120, 120, 6, C_ORANGE);
        gfx_fill_circle(120, 120, 2, C_BLACK);

        g_os.prev_a_hour = (int8_t)g_os.now.hour;
        g_os.prev_a_min = (int8_t)g_os.now.min;
        g_os.prev_a_sec = (int8_t)g_os.now.sec;
    }
}

static void draw_face_duo(int full) {
    if (full) {
        gfx_clear(C_BLACK);
        g_os.prev_hour = -1;
        g_os.prev_min = -1;
        g_os.prev_sec = -1;
    }
    if (full || g_os.now.hour != g_os.prev_hour) {
        gfx_big_digit(46, 16, g_os.now.hour / 10, C_WHITE, C_BLACK, 64, 90, 13);
        gfx_big_digit(130, 16, g_os.now.hour % 10, C_WHITE, C_BLACK, 64, 90, 13);
        g_os.prev_hour = (int8_t)g_os.now.hour;
    }
    if (full || g_os.now.min != g_os.prev_min) {
        gfx_big_digit(46, 118, g_os.now.min / 10, C_ORANGE, C_BLACK, 64, 90, 13);
        gfx_big_digit(130, 118, g_os.now.min % 10, C_ORANGE, C_BLACK, 64, 90, 13);
        g_os.prev_min = (int8_t)g_os.now.min;
    }
    if (full || g_os.now.sec != g_os.prev_sec) {
        char line[18];
        fmt2(line, g_os.now.day);
        line[2] = ' ';
        const char *mn = mon_name(g_os.now.month);
        line[3] = mn[0]; line[4] = mn[1]; line[5] = mn[2];
        line[6] = ' '; line[7] = ' ';
        fmt2(line + 8, g_os.now.sec);
        line[10] = 's'; line[11] = '\0';
        gfx_text_center(120, 218, line, C_MUTED, C_BLACK, 2);
        g_os.prev_sec = (int8_t)g_os.now.sec;
    }
}

/* ---------- App Grid & Apps ---------- */

typedef struct {
    const char *label;
    uint16_t bg;
    watch_screen_t target;
} app_item_t;

static const app_item_t app_grid[6] = {
    { "Sekund.",  C_ORANGE, SCR_STOPWATCH  },
    { "Taymer",   C_BLUE,   SCR_TIMER      },
    { "Fonar",    C_PILL,   SCR_FLASHLIGHT },
    { "Kalkul.",  C_CARD,   SCR_CALC       },
    { "Vaqt",     C_GREEN,  SCR_CLOCK_SET  },
    { "Sozlama",  C_BORDER, SCR_SETTINGS   },
};

static void draw_app_icon(int idx, int cx, int cy) {
    switch (idx) {
    case 0: /* Stopwatch */
        gfx_ring(cx, cy + 2, 16, 12, C_WHITE);
        gfx_rect(cx - 5, cy - 18, 10, 4, C_WHITE);
        gfx_line(cx, cy + 2, cx, cy - 8, C_WHITE, 2);
        gfx_line(cx, cy + 2, cx + 8, cy + 2, C_WHITE, 2);
        break;
    case 1: /* Timer */
        gfx_arc_progress(cx, cy, 17, 12, 70, C_WHITE, C_CYAN);
        gfx_text_center(cx, cy - 6, "5m", C_WHITE, C_BLUE, 2);
        break;
    case 2: /* Flashlight */
        gfx_round_rect(cx - 8, cy - 16, 16, 12, 4, C_YELLOW);
        gfx_rect(cx - 5, cy - 3, 10, 19, C_WHITE);
        gfx_fill_circle(cx, cy + 5, 2, C_PILL);
        break;
    case 3: /* Calc */
        gfx_text(cx - 14, cy - 13, "+", C_WHITE, C_CARD, 2);
        gfx_text(cx + 4,  cy - 13, "-", C_ORANGE, C_CARD, 2);
        gfx_text(cx - 14, cy + 3,  "x", C_ORANGE, C_CARD, 2);
        gfx_text(cx + 4,  cy + 3,  "=", C_GREEN, C_CARD, 2);
        break;
    case 4: /* Clock */
        gfx_fill_circle(cx, cy, 17, C_WHITE);
        gfx_line(cx, cy, cx, cy - 10, C_BLACK, 3);
        gfx_line(cx, cy, cx + 8, cy, C_BLACK, 3);
        break;
    case 5: /* Settings */
        gfx_ring(cx, cy, 15, 9, C_WHITE);
        gfx_fill_circle(cx, cy, 4, C_ORANGE);
        gfx_rect(cx - 2, cy - 19, 4, 38, C_WHITE);
        gfx_rect(cx - 19, cy - 2, 38, 4, C_WHITE);
        gfx_fill_circle(cx, cy, 7, C_BORDER);
        break;
    }
}

static void draw_apps(void) {
    gfx_clear(C_BLACK);
    draw_header("Ilovalar", C_ORANGE);
    for (int i = 0; i < 6; i++) {
        int col = i % 3;
        int row = i / 3;
        int bx = 12 + col * 74;
        int by = 36 + row * 98;
        gfx_round_rect(bx, by, 68, 68, 18, app_grid[i].bg);
        draw_app_icon(i, bx + 34, by + 34);
        gfx_text_center(bx + 34, by + 74, app_grid[i].label, C_WHITE, C_BLACK, 1);
    }
}

static void draw_quick(void) {
    gfx_clear(C_BLACK);
    draw_header("Boshqaruv", C_CYAN);

    /* Battery card */
    char vbuf[24];
    char mvbuf[8];
    fmt_int(mvbuf, g_os.bat_mv);
    gfx_round_rect(12, 34, 216, 42, 14, C_CARD);
    gfx_text(24, 48, "Batareya:", C_MUTED, C_CARD, 2);
    fmt2(vbuf, g_os.bat_pct >= 100 ? 99 : g_os.bat_pct);
    vbuf[2] = '%'; vbuf[3] = '\0';
    gfx_text(138, 48, vbuf, C_GREEN, C_CARD, 2);
    gfx_text(184, 52, mvbuf, C_MUTED, C_CARD, 1);

    /* Brightness card */
    gfx_round_rect(12, 84, 216, 62, 14, C_CARD);
    gfx_text_center(120, 92, "Yorug'lik", C_MUTED, C_CARD, 1);
    gfx_round_rect(22, 106, 40, 30, 10, C_PILL);
    gfx_text(36, 114, "-", C_WHITE, C_PILL, 2);
    for (int b = 1; b <= 6; b++) {
        gfx_fill_circle(70 + b * 14, 121, 5, (b <= g_os.brightness) ? C_ORANGE : C_BORDER);
    }
    gfx_round_rect(178, 106, 40, 30, 10, C_PILL);
    gfx_text(192, 114, "+", C_WHITE, C_PILL, 2);

    /* Action buttons */
    gfx_round_rect(12, 158, 102, 62, 16, C_PILL);
    gfx_text_center(63, 182, "Fonar", C_YELLOW, C_PILL, 2);

    gfx_round_rect(126, 158, 102, 62, 16, C_RED);
    gfx_text_center(177, 174, "USB", C_WHITE, C_RED, 2);
    gfx_text_center(177, 194, "Update", C_WHITE, C_RED, 2);
}

static void draw_stopwatch(int full) {
    if (full) {
        gfx_clear(C_BLACK);
        draw_header("Sekundomer", C_ORANGE);
        gfx_round_rect(14, 166, 98, 52, 24, C_PILL);
        gfx_text_center(63, 184, g_os.sw_running ? "Lap" : "Qayta", C_WHITE, C_PILL, 2);
        uint16_t rc = g_os.sw_running ? C_RED : C_GREEN;
        gfx_round_rect(128, 166, 98, 52, 24, rc);
        gfx_text_center(177, 184, g_os.sw_running ? "To'xta" : "Boshla", C_WHITE, rc, 2);
        g_os.sw_last_draw_ds = 0xFFFFFFFFUL;
    }

    uint32_t ds_total = g_os.sw_ms / 100U;
    if (full || ds_total != g_os.sw_last_draw_ds) {
        uint32_t s = ds_total / 10U;
        uint32_t m = (s / 60U) % 100U;
        uint32_t sec = s % 60U;
        uint32_t ds = ds_total % 10U;
        gfx_big_digit(12, 54, (int)(m / 10U), C_WHITE, C_BLACK, 32, 56, 7);
        gfx_big_digit(48, 54, (int)(m % 10U), C_WHITE, C_BLACK, 32, 56, 7);
        gfx_big_colon(83, 54, C_ORANGE, C_BLACK, 56, 6);
        gfx_big_digit(94, 54, (int)(sec / 10U), C_WHITE, C_BLACK, 32, 56, 7);
        gfx_big_digit(130, 54, (int)(sec % 10U), C_WHITE, C_BLACK, 32, 56, 7);
        char dstr[3] = { '.', (char)('0' + ds), '\0' };
        gfx_text(168, 86, dstr, C_ORANGE, C_BLACK, 3);

        char lbuf[16] = "Lap: ";
        fmt_mmss_ds(lbuf + 5, g_os.sw_lap_ms);
        gfx_round_rect(28, 124, 184, 28, 14, C_CARD);
        gfx_text_center(120, 131, lbuf, C_MUTED, C_CARD, 2);
        g_os.sw_last_draw_ds = ds_total;
    }
}

static void draw_timer(int full) {
    if (full) {
        gfx_clear(C_BLACK);
        draw_header("Taymer", C_CYAN);

        /* Presets */
        static const char *plabels[4] = {"1m", "3m", "5m", "10m"};
        for (int i = 0; i < 4; i++) {
            int px = 10 + i * 56;
            gfx_round_rect(px, 160, 50, 26, 12, C_CARD);
            gfx_text_center(px + 25, 166, plabels[i], C_CYAN, C_CARD, 2);
        }

        gfx_round_rect(14, 194, 98, 40, 20, C_PILL);
        gfx_text_center(63, 206, "Qayta", C_WHITE, C_PILL, 2);
        uint16_t rc = g_os.tm_alarm ? C_ORANGE : (g_os.tm_running ? C_RED : C_GREEN);
        gfx_round_rect(128, 194, 98, 40, 20, rc);
        gfx_text_center(177, 206, g_os.tm_alarm ? "OK" : (g_os.tm_running ? "To'xta" : "Boshla"), C_WHITE, rc, 2);
        g_os.tm_last_draw_s = -1;
    }

    int32_t s_now = (int32_t)((g_os.tm_rem_ms + 999U) / 1000U);
    if (g_os.tm_rem_ms == 0) s_now = 0;
    if (full || s_now != g_os.tm_last_draw_s) {
        uint8_t pct = g_os.tm_total_ms ? (uint8_t)((g_os.tm_rem_ms * 100UL) / g_os.tm_total_ms) : 0;
        gfx_arc_progress(120, 94, 56, 48, pct, g_os.tm_alarm ? C_RED : C_CYAN, C_CARD);
        char tbuf[8];
        fmt_mmss(tbuf, g_os.tm_rem_ms);
        gfx_text_center(120, 86, tbuf, C_WHITE, C_BLACK, 2);
        g_os.tm_last_draw_s = s_now;
    }
}

static void draw_flashlight(void) {
    uint16_t c = (g_os.flash_strobe && g_os.flash_phase) ? C_BLACK : C_WHITE;
    gfx_clear(c);
    if (!g_os.flash_strobe || !g_os.flash_phase) {
        gfx_round_rect(54, 188, 132, 34, 17, C_PILL);
        gfx_text_center(120, 198, g_os.flash_strobe ? "STROBE ON" : "SOS / STROBE", C_WHITE, C_PILL, 1);
    }
}

static const char calc_keys[16] = {
    '7','8','9','/',
    '4','5','6','*',
    '1','2','3','-',
    'C','0','=','+'
};

static void draw_calc(int full) {
    if (full) gfx_clear(C_BLACK);
    gfx_round_rect(8, 6, 224, 52, 12, C_CARD);
    gfx_round_rect(14, 14, 34, 36, 10, C_PILL);
    gfx_text(25, 24, "<", C_ORANGE, C_PILL, 2);

    char num[16];
    if (g_os.calc_err) {
        num[0] = 'X'; num[1] = 'a'; num[2] = 't'; num[3] = 'o'; num[4] = '\0';
    } else {
        fmt_int(num, g_os.calc_val);
    }
    int sc = 3;
    int tw = gfx_text_width(num, sc);
    if (tw > 164) { sc = 2; tw = gfx_text_width(num, sc); }
    gfx_text(224 - tw, (sc == 3) ? 22 : 26, num, C_WHITE, C_CARD, sc);

    if (full) {
        for (int i = 0; i < 16; i++) {
            int col = i % 4;
            int row = i / 4;
            int x = 8 + col * 57;
            int y = 66 + row * 43;
            char k = calc_keys[i];
            uint16_t bg = (col == 3) ? C_ORANGE : ((k == 'C') ? C_RED : ((k == '=') ? C_GREEN : C_PILL));
            gfx_round_rect(x, y, 52, 38, 10, bg);
            char ks[2] = { k, '\0' };
            gfx_text_center(x + 26, y + 12, ks, C_WHITE, bg, 2);
        }
    }
}

static void draw_clock_set(void) {
    gfx_clear(C_BLACK);
    draw_header("Vaqt/Sana", C_GREEN);
    static const char *labels[5] = { "Soat", "Daq.", "Kun", "Oy", "Yil" };
    uint16_t vals[5] = {
        g_os.edit_dt.hour, g_os.edit_dt.min, g_os.edit_dt.day,
        g_os.edit_dt.month, g_os.edit_dt.year
    };
    for (int i = 0; i < 5; i++) {
        int y = 32 + i * 32;
        char vb[8];
        if (i == 4) fmt_int(vb, vals[i]);
        else fmt2(vb, vals[i]);
        gfx_round_rect(10, y, 220, 28, 8, C_CARD);
        gfx_text(18, y + 7, labels[i], C_MUTED, C_CARD, 2);
        gfx_round_rect(108, y + 3, 28, 22, 6, C_PILL);
        gfx_text(117, y + 7, "-", C_WHITE, C_PILL, 2);
        gfx_text_center(166, y + 7, vb, C_WHITE, C_CARD, 2);
        gfx_round_rect(196, y + 3, 28, 22, 6, C_PILL);
        gfx_text(205, y + 7, "+", C_WHITE, C_PILL, 2);
    }
    gfx_round_rect(30, 198, 180, 34, 17, C_GREEN);
    gfx_text_center(120, 208, "Saqlash", C_BLACK, C_GREEN, 2);
}

static void draw_settings(void) {
    gfx_clear(C_BLACK);
    draw_header("Sozlamalar", C_BLUE);

    /* Row 1: Brightness */
    char bstr[4] = { (char)('0' + g_os.brightness), '/', '6', '\0' };
    gfx_round_rect(10, 34, 220, 40, 12, C_CARD);
    gfx_text(16, 46, "Yorug'lik", C_WHITE, C_CARD, 2);
    gfx_round_rect(130, 40, 24, 28, 8, C_PILL);
    gfx_text(137, 46, "-", C_WHITE, C_PILL, 2);
    gfx_text(158, 46, bstr, C_ORANGE, C_CARD, 2);
    gfx_round_rect(198, 40, 26, 28, 8, C_PILL);
    gfx_text(206, 46, "+", C_WHITE, C_PILL, 2);

    /* Row 2: Sleep timeout */
    char sstr[6];
    fmt_int(sstr, g_os.sleep_sec);
    int sl = 0; while (sstr[sl]) sl++;
    sstr[sl++] = 's'; sstr[sl] = '\0';
    gfx_round_rect(10, 82, 220, 40, 12, C_CARD);
    gfx_text(18, 94, "Ekran uyqu:", C_WHITE, C_CARD, 2);
    gfx_text(168, 94, sstr, C_CYAN, C_CARD, 2);

    /* Row 3: USB Update */
    uint16_t ubg = g_os.usbdl_confirm ? C_ORANGE : C_BLUE;
    gfx_round_rect(10, 130, 220, 44, 12, ubg);
    gfx_text_center(120, 144, g_os.usbdl_confirm ? "Bosing: BROM!" : "USB Update Mode", C_WHITE, ubg, 2);

    /* Row 4: Power Off */
    gfx_round_rect(10, 184, 220, 44, 12, C_RED);
    gfx_text_center(120, 198, "Soatni o'chirish", C_WHITE, C_RED, 2);
}

static void enter_screen_dir(watch_screen_t s, int8_t dx, int8_t dy) {
    if (g_os.scr == SCR_FLASHLIGHT && s != SCR_FLASHLIGHT) {
        lcd_backlight(1, g_os.brightness);
    }
    g_os.scr = s;
    g_os.dirty = 1;
    g_os.anim_dx = dx;
    g_os.anim_dy = dy;
    g_os.usbdl_confirm = 0;
    if (s == SCR_FLASHLIGHT) {
        g_os.flash_strobe = 0;
        g_os.flash_phase = 0;
        lcd_backlight(1, 6);
    } else if (s == SCR_CLOCK_SET) {
        g_os.edit_dt = g_os.now;
    }
}

static void enter_screen(watch_screen_t s) {
    enter_screen_dir(s, 1, 0);
}

static void handle_tap(int x, int y) {
    /* Global top-left back button on non-face screens (except Flashlight) */
    if (g_os.scr != SCR_FACE && g_os.scr != SCR_FLASHLIGHT && g_os.scr != SCR_CALC &&
        pt_in(x, y, 0, 0, 72, 34)) {
        enter_screen_dir((g_os.scr == SCR_APPS || g_os.scr == SCR_QUICK) ? SCR_FACE : SCR_APPS, -1, 0);
        return;
    }

    switch (g_os.scr) {
    case SCR_FACE:
        if (g_os.face_idx == 0 && y >= 166) {
            if (x < 82) enter_screen(SCR_STOPWATCH);
            else if (x < 158) enter_screen(SCR_APPS);
            else enter_screen(SCR_TIMER);
        }
        break;

    case SCR_APPS:
        for (int i = 0; i < 6; i++) {
            int bx = 12 + (i % 3) * 74;
            int by = 36 + (i / 3) * 98;
            if (pt_in(x, y, bx, by, 68, 86)) {
                enter_screen(app_grid[i].target);
                return;
            }
        }
        break;

    case SCR_QUICK:
        if (pt_in(x, y, 14, 98, 56, 46) && g_os.brightness > 1) {
            g_os.brightness--;
            lcd_backlight(1, g_os.brightness);
            g_os.dirty = 1;
        } else if (pt_in(x, y, 170, 98, 56, 46) && g_os.brightness < 6) {
            g_os.brightness++;
            lcd_backlight(1, g_os.brightness);
            g_os.dirty = 1;
        } else if (pt_in(x, y, 12, 158, 102, 62)) {
            enter_screen(SCR_FLASHLIGHT);
        } else if (pt_in(x, y, 126, 158, 102, 62)) {
            enter_screen(SCR_SETTINGS);
        }
        break;

    case SCR_STOPWATCH:
        if (y >= 160) {
            if (x < 120) {
                if (g_os.sw_running) g_os.sw_lap_ms = g_os.sw_ms;
                else { g_os.sw_ms = 0; g_os.sw_lap_ms = 0; }
            } else {
                g_os.sw_running = !g_os.sw_running;
            }
            g_os.dirty = 1;
        }
        break;

    case SCR_TIMER:
        if (pt_in(x, y, 8, 154, 224, 34) && !g_os.tm_running) {
            static const uint16_t mins[4] = {1, 3, 5, 10};
            int idx = (x - 10) / 56;
            if (idx >= 0 && idx < 4) {
                g_os.tm_total_ms = (uint32_t)mins[idx] * 60000UL;
                g_os.tm_rem_ms = g_os.tm_total_ms;
                g_os.tm_alarm = 0;
                g_os.dirty = 1;
            }
        } else if (y >= 192) {
            if (x < 120) {
                g_os.tm_running = 0;
                g_os.tm_alarm = 0;
                g_os.tm_rem_ms = g_os.tm_total_ms;
            } else {
                if (g_os.tm_alarm) {
                    g_os.tm_alarm = 0;
                    g_os.tm_rem_ms = g_os.tm_total_ms;
                } else {
                    if (g_os.tm_rem_ms == 0) g_os.tm_rem_ms = g_os.tm_total_ms;
                    g_os.tm_running = !g_os.tm_running;
                }
            }
            g_os.dirty = 1;
        }
        break;

    case SCR_FLASHLIGHT:
        g_os.flash_strobe = !g_os.flash_strobe;
        g_os.flash_phase = 0;
        g_os.dirty = 1;
        break;

    case SCR_CALC:
        if (pt_in(x, y, 8, 6, 56, 52)) {
            enter_screen(SCR_APPS);
            return;
        }
        if (y >= 64) {
            int col = (x - 8) / 57;
            int row = (y - 66) / 43;
            if (col >= 0 && col < 4 && row >= 0 && row < 4) {
                char k = calc_keys[row * 4 + col];
                if (k >= '0' && k <= '9') {
                    g_os.calc_err = 0;
                    if (g_os.calc_new_num) { g_os.calc_val = 0; g_os.calc_new_num = 0; }
                    if (g_os.calc_val < 9999999L && g_os.calc_val > -9999999L) {
                        g_os.calc_val = g_os.calc_val * 10 + (k - '0');
                    }
                } else if (k == 'C') {
                    g_os.calc_val = 0; g_os.calc_acc = 0; g_os.calc_op = 0;
                    g_os.calc_new_num = 1; g_os.calc_err = 0;
                } else {
                    if (g_os.calc_op && !g_os.calc_new_num) {
                        if (g_os.calc_op == '+') g_os.calc_val = g_os.calc_acc + g_os.calc_val;
                        else if (g_os.calc_op == '-') g_os.calc_val = g_os.calc_acc - g_os.calc_val;
                        else if (g_os.calc_op == '*') g_os.calc_val = g_os.calc_acc * g_os.calc_val;
                        else if (g_os.calc_op == '/') {
                            if (g_os.calc_val == 0) g_os.calc_err = 1;
                            else g_os.calc_val = g_os.calc_acc / g_os.calc_val;
                        }
                    }
                    if (k == '=') {
                        g_os.calc_op = 0;
                    } else {
                        g_os.calc_acc = g_os.calc_val;
                        g_os.calc_op = k;
                    }
                    g_os.calc_new_num = 1;
                }
                if (g_os.has_psram) {
                    g_os.dirty = 1;
                    g_os.anim_dx = 0;
                    g_os.anim_dy = 0;
                } else {
                    draw_calc(0);
                }
            }
        }
        break;

    case SCR_CLOCK_SET:
        if (y >= 32 && y < 192) {
            int row = (y - 32) / 32;
            int delta = 0;
            if (pt_in(x, y, 100, 32 + row * 32, 42, 30)) delta = -1;
            else if (pt_in(x, y, 190, 32 + row * 32, 42, 30)) delta = 1;
            if (delta != 0) {
                if (row == 0) g_os.edit_dt.hour = (uint8_t)((g_os.edit_dt.hour + 24 + delta) % 24);
                else if (row == 1) g_os.edit_dt.min = (uint8_t)((g_os.edit_dt.min + 60 + delta) % 60);
                else if (row == 2) g_os.edit_dt.day = (uint8_t)(((g_os.edit_dt.day - 1 + 31 + delta) % 31) + 1);
                else if (row == 3) g_os.edit_dt.month = (uint8_t)(((g_os.edit_dt.month - 1 + 12 + delta) % 12) + 1);
                else if (row == 4) g_os.edit_dt.year = (uint16_t)(g_os.edit_dt.year + delta);
                g_os.dirty = 1;
            }
        } else if (pt_in(x, y, 30, 196, 180, 40)) {
            g_os.edit_dt.sec = 0;
            rtc_set(&g_os.edit_dt);
            rtc_get(&g_os.now);
            pmu_vibr_ms(40);
            enter_screen(SCR_FACE);
        }
        break;

    case SCR_SETTINGS:
        if (pt_in(x, y, 128, 34, 40, 40) && g_os.brightness > 1) {
            g_os.brightness--;
            lcd_backlight(1, g_os.brightness);
            g_os.dirty = 1;
        } else if (pt_in(x, y, 192, 34, 42, 40) && g_os.brightness < 6) {
            g_os.brightness++;
            lcd_backlight(1, g_os.brightness);
            g_os.dirty = 1;
        } else if (pt_in(x, y, 10, 82, 220, 40)) {
            g_os.sleep_sec = (g_os.sleep_sec == 15) ? 30 : ((g_os.sleep_sec == 30) ? 60 : 15);
            g_os.dirty = 1;
        } else if (pt_in(x, y, 10, 130, 220, 44)) {
            if (!g_os.usbdl_confirm) {
                g_os.usbdl_confirm = 1;
                g_os.dirty = 1;
            } else {
                gfx_clear(C_BLACK);
                gfx_text_center(120, 104, "USB UPDATE...", C_ORANGE, C_BLACK, 2);
                pmu_reboot_usbdl();
            }
        } else if (pt_in(x, y, 10, 184, 220, 44)) {
            lcd_backlight(0, 0);
            lcd_sleep(1);
            pmu_power_off();
        }
        break;
    }
}

static void handle_swipe(int dx, int dy) {
    int adx = (dx < 0) ? -dx : dx;
    int ady = (dy < 0) ? -dy : dy;
    if (adx > ady) {
        if (g_os.scr == SCR_FACE) {
            if (dx < 0) {
                g_os.face_idx = (uint8_t)((g_os.face_idx + 1U) % FACE_COUNT);
                g_os.anim_dx = 1;
            } else {
                g_os.face_idx = (uint8_t)((g_os.face_idx + FACE_COUNT - 1U) % FACE_COUNT);
                g_os.anim_dx = -1;
            }
            g_os.anim_dy = 0;
            g_os.dirty = 1;
        } else if (dx > 50) {
            enter_screen_dir((g_os.scr == SCR_APPS || g_os.scr == SCR_QUICK) ? SCR_FACE : SCR_APPS, -1, 0);
        }
    } else {
        if (g_os.scr == SCR_FACE) {
            if (dy < 0) enter_screen_dir(SCR_APPS, 0, 1);
            else enter_screen_dir(SCR_QUICK, 0, -1);
        } else if (g_os.scr == SCR_APPS && dy > 50) {
            enter_screen_dir(SCR_FACE, 0, -1);
        } else if (g_os.scr == SCR_QUICK && dy < -50) {
            enter_screen_dir(SCR_FACE, 0, 1);
        } else if (g_os.scr == SCR_FLASHLIGHT) {
            enter_screen_dir(SCR_APPS, -1, 0);
        }
    }
}

static void set_sleep(int sleep) {
    if (sleep && !g_os.sleeping) {
        g_os.sleeping = 1;
        lcd_backlight(0, 0);
        lcd_sleep(1);
    } else if (!sleep && g_os.sleeping) {
        g_os.sleeping = 0;
        lcd_sleep(0);
        lcd_backlight(1, (g_os.scr == SCR_FLASHLIGHT) ? 6 : g_os.brightness);
        g_os.dirty = 1;
    }
}

void watchos_init(void) {
    pmu_init();
    g_os.brightness = 5;
    lcd_backlight(1, g_os.brightness);
    rtc_init();
    lcd_init();
    touch_init();

    g_os.scr = SCR_FACE;
    g_os.face_idx = 0;
    g_os.sleep_sec = 20;
    g_os.sleeping = 0;
    g_os.dirty = 1;
    g_os.tm_total_ms = 60000UL;
    g_os.tm_rem_ms = 60000UL;
    g_os.calc_new_num = 1;

    /* Detect SF_BOOT-initialized 4MB PSRAM for 60FPS dual-layer Hardware LCDIF DMA */
    volatile uint32_t *psram_probe = (volatile uint32_t *)0x00100000UL;
    *psram_probe = 0x5A5AA5A5UL;
    g_os.has_psram = (*psram_probe == 0x5A5AA5A5UL) ? 1U : 0U;
    g_os.fb_idx = 0;

    g_os.last_tick_us = USCNTI_VAL;
    rtc_get(&g_os.now);
    refresh_battery();
    g_os.next_bat_ms = 10000UL;
    g_os.last_activity_ms = 0;

    lcd_backlight(1, g_os.brightness);
}

static void draw_screen_content(int full) {
    switch (g_os.scr) {
    case SCR_FACE:
        if (g_os.face_idx == 0) draw_face_modular(full);
        else if (g_os.face_idx == 1) draw_face_analog(full);
        else draw_face_duo(full);
        break;
    case SCR_APPS:       draw_apps(); break;
    case SCR_QUICK:      draw_quick(); break;
    case SCR_STOPWATCH:  draw_stopwatch(full); break;
    case SCR_TIMER:      draw_timer(full); break;
    case SCR_FLASHLIGHT: draw_flashlight(); break;
    case SCR_CALC:       draw_calc(full); break;
    case SCR_CLOCK_SET:  draw_clock_set(); break;
    case SCR_SETTINGS:   draw_settings(); break;
    }
}

void watchos_tick(void) {
    static uint32_t now_ms = 0;
    static uint32_t us_acc = 0;

    uint32_t cur_us = USCNTI_VAL;
    us_acc += (uint32_t)(cur_us - g_os.last_tick_us);
    g_os.last_tick_us = cur_us;
    uint32_t dt_ms = us_acc / 1000U;
    if (dt_ms > 0) {
        us_acc %= 1000U;
        now_ms += dt_ms;

        if (g_os.sw_running) g_os.sw_ms += dt_ms;
        if (g_os.tm_running && !g_os.tm_alarm) {
            if (g_os.tm_rem_ms > dt_ms) g_os.tm_rem_ms -= dt_ms;
            else {
                g_os.tm_rem_ms = 0;
                g_os.tm_running = 0;
                g_os.tm_alarm = 1;
                set_sleep(0);
                enter_screen(SCR_TIMER);
                pmu_vibr_ms(180);
            }
        }
        if (g_os.tm_alarm && (now_ms % 1200U) < dt_ms) {
            pmu_vibr_ms(100);
        }
        if (g_os.scr == SCR_FLASHLIGHT && g_os.flash_strobe) {
            g_os.flash_ms += dt_ms;
            if (g_os.flash_ms >= 220U) {
                g_os.flash_ms = 0;
                g_os.flash_phase = !g_os.flash_phase;
                g_os.dirty = 1;
            }
        }
    }

    rtc_get(&g_os.now);
    if (now_ms >= g_os.next_bat_ms) {
        refresh_battery();
        g_os.next_bat_ms = now_ms + 15000UL;
    }

    /* Power key handling */
    int kdown = pwrkey_is_pressed();
    if (kdown && !g_os.key_was_down) {
        g_os.key_was_down = 1;
        g_os.key_down_ms = now_ms;
    } else if (!kdown && g_os.key_was_down) {
        uint32_t held = now_ms - g_os.key_down_ms;
        g_os.key_was_down = 0;
        g_os.last_activity_ms = now_ms;
        if (g_os.sleeping) {
            set_sleep(0);
        } else if (held >= 1800U) {
            enter_screen(SCR_SETTINGS);
        } else {
            if (g_os.scr == SCR_FACE) set_sleep(1);
            else enter_screen(SCR_FACE);
        }
    }

    /* Touch handling */
    touch_point_t pt;
    if (!g_os.sleeping) {
        if (touch_read(&pt) && pt.points > 0 && pt.x < LCD_WIDTH && pt.y < LCD_HEIGHT) {
            g_os.last_activity_ms = now_ms;
            g_os.touch_miss = 0;
            if (!g_os.touch_down) {
                g_os.touch_down = 1;
                g_os.down_x = (int16_t)pt.x;
                g_os.down_y = (int16_t)pt.y;
            }
            g_os.cur_x = (int16_t)pt.x;
            g_os.cur_y = (int16_t)pt.y;
        } else if (g_os.touch_down) {
            if (++g_os.touch_miss >= 2U) {
                g_os.touch_down = 0;
                int dx = g_os.cur_x - g_os.down_x;
                int dy = g_os.cur_y - g_os.down_y;
                if (dx > 28 || dx < -28 || dy > 28 || dy < -28) {
                    handle_swipe(dx, dy);
                } else {
                    handle_tap(g_os.down_x, g_os.down_y);
                }
            }
        }
    } else if (touch_irq_active()) {
        g_os.last_activity_ms = now_ms;
        set_sleep(0);
    }

    /* Auto sleep (disabled while stopwatch/timer/flashlight active) */
    if (!g_os.sleeping && g_os.scr != SCR_FLASHLIGHT && !g_os.sw_running && !g_os.tm_running) {
        if ((now_ms - g_os.last_activity_ms) >= (uint32_t)g_os.sleep_sec * 1000UL) {
            set_sleep(1);
        }
    }

    if (g_os.sleeping) {
        delay_ms(40);
        return;
    }

    /* Hardware PSRAM DMA path (~8ms/frame, 60FPS dual-layer slides!) or strip fallback */
    int full = g_os.dirty;
    g_os.dirty = 0;
    if (g_os.has_psram) {
        if (full) {
            if (g_os.anim_dx || g_os.anim_dy) {
                static const int16_t ease[6] = { 180, 115, 64, 28, 8, 0 };
                uint16_t *prev_fb = fb_ptr(g_os.fb_idx);
                g_os.fb_idx ^= 1U;
                uint16_t *curr_fb = fb_ptr(g_os.fb_idx);
                gfx_set_fb(curr_fb);
                draw_screen_content(1);
                gfx_set_fb(0);
                for (int i = 0; i < 6; i++) {
                    int ox1 = g_os.anim_dx * ease[i];
                    int oy1 = g_os.anim_dy * ease[i];
                    int ox0 = ox1 - g_os.anim_dx * LCD_WIDTH;
                    int oy0 = oy1 - g_os.anim_dy * LCD_HEIGHT;
                    lcd_dma_composite(prev_fb, ox0, oy0, curr_fb, ox1, oy1);
                }
            } else {
                uint16_t *curr_fb = fb_ptr(g_os.fb_idx);
                gfx_set_fb(curr_fb);
                draw_screen_content(1);
                gfx_set_fb(0);
                lcd_dma_composite(curr_fb, 0, 0, 0, 0, 0);
            }
            g_os.anim_dx = 0;
            g_os.anim_dy = 0;
        } else {
            int need_dma = 0;
            if (g_os.scr == SCR_FACE) {
                int8_t p = (g_os.face_idx == 1) ? g_os.prev_a_sec : g_os.prev_sec;
                if ((int8_t)g_os.now.sec != p) need_dma = 1;
            } else if (g_os.scr == SCR_STOPWATCH) {
                if ((g_os.sw_ms / 100U) != g_os.sw_last_draw_ds) need_dma = 1;
            } else if (g_os.scr == SCR_TIMER) {
                int32_t sn = g_os.tm_rem_ms ? (int32_t)((g_os.tm_rem_ms + 999U) / 1000U) : 0;
                if (sn != g_os.tm_last_draw_s) need_dma = 1;
            }
            if (need_dma) {
                uint16_t *curr_fb = fb_ptr(g_os.fb_idx);
                gfx_set_fb(curr_fb);
                draw_screen_content(0);
                gfx_set_fb(0);
                lcd_dma_composite(curr_fb, 0, 0, 0, 0, 0);
            }
        }
    } else if (full) {
        static const int16_t anim_steps[3] = { 96, 28, 0 };
        int start_s = (g_os.anim_dx || g_os.anim_dy) ? 0 : 2;
        uint16_t bg = (g_os.scr == SCR_FLASHLIGHT && (!g_os.flash_strobe || !g_os.flash_phase)) ? C_WHITE : C_BLACK;
        for (int s = start_s; s < 3; s++) {
            gfx_set_offset(g_os.anim_dx * anim_steps[s], g_os.anim_dy * anim_steps[s]);
            for (int sy = 0; sy < LCD_HEIGHT; sy += GFX_STRIP_H) {
                gfx_strip_begin(sy, bg);
                draw_screen_content(1);
                gfx_strip_end(sy);
            }
        }
        gfx_set_offset(0, 0);
        g_os.anim_dx = 0;
        g_os.anim_dy = 0;
    } else {
        switch (g_os.scr) {
        case SCR_FACE:
            if (g_os.face_idx == 0) draw_face_modular(0);
            else if (g_os.face_idx == 1) draw_face_analog(0);
            else draw_face_duo(0);
            break;
        case SCR_STOPWATCH:  draw_stopwatch(0); break;
        case SCR_TIMER:      draw_timer(0); break;
        default: break;
        }
    }

    delay_ms(20);
}
