#include "pmu_key.h"
#include "mt6261_regs.h"

#define RTC_BBPU      REG16(RTC_BASE + 0x0000)
#define RTC_IRQ_STA   REG16(RTC_BASE + 0x0004)
#define RTC_IRQ_EN    REG16(RTC_BASE + 0x0008)
#define RTC_CII_EN    REG16(RTC_BASE + 0x000C)
#define RTC_AL_MASK   REG16(RTC_BASE + 0x0010)
#define RTC_TC_SEC    REG16(RTC_BASE + 0x0014)
#define RTC_TC_MIN    REG16(RTC_BASE + 0x0018)
#define RTC_TC_HOU    REG16(RTC_BASE + 0x001C)
#define RTC_TC_DOM    REG16(RTC_BASE + 0x0020)
#define RTC_TC_DOW    REG16(RTC_BASE + 0x0024)
#define RTC_TC_MTH    REG16(RTC_BASE + 0x0028)
#define RTC_TC_YEA    REG16(RTC_BASE + 0x002C)
#define RTC_OSC32CON  REG16(RTC_BASE + 0x004C)
#define RTC_POWERKEY1 REG16(RTC_BASE + 0x0050)
#define RTC_POWERKEY2 REG16(RTC_BASE + 0x0054)
#define RTC_PROT      REG16(RTC_BASE + 0x0068)
#define RTC_WRTGR     REG16(RTC_BASE + 0x0074)
#define RTC_CON       REG16(RTC_BASE + 0x0078)

#define AUXADC_CON0   REG16(AUXADC_BASE + 0x0000)
#define AUXADC_CON1   REG16(AUXADC_BASE + 0x0004)
#define AUXADC_CON2   REG16(AUXADC_BASE + 0x0008)
#define AUXADC_CON3   REG16(AUXADC_BASE + 0x000C)
#define AUXADC_DAT0   REG16(AUXADC_BASE + 0x0010)

static void rtc_wait_cbusy(void) {
    uint32_t t0 = USCNTI_VAL;
    while ((RTC_BBPU & (1U << 6)) && (uint32_t)(USCNTI_VAL - t0) < 100000U) {}
}

static void rtc_update(void) {
    RTC_WRTGR = 1U;
    rtc_wait_cbusy();
}

static void rtc_unprotect(void) {
    RTC_PROT = 0x586AU;
    rtc_update();
    RTC_PROT = 0x9136U;
    rtc_update();
}

void pmu_init(void) {
    WDT_MODE = 0x2200U;
    USCNT_CON = 0x11530001UL;
    ACFG_CLK_CON_CLR = 0xFFFFU;

    REG16(PMU_BASE + 0x00C0) &= ~1U;     /* CCI_SRCCLKEN = 0 */
    REG16(PMU_BASE + 0x01B0) = 0x0820U;  /* VIBR 2.8V disabled + SS_BYPASS */
    STRUP_CON0 |= 0x0008U;
    REG16(PMU_BASE + 0x0A84) |= 0x0008U; /* RG_PMU_PGDET_DIS */
    CHR_CON10 &= ~((1U << 14) | (1U << 15));
}

int pwrkey_is_pressed(void) {
    return ((STRUP_CON0 >> 15) & 1U) == 0;
}

void pmu_vibr_ms(uint16_t ms) {
    REG16(PMU_BASE + 0x01B0) = 0x0823U;
    delay_ms(ms);
    REG16(PMU_BASE + 0x01B0) = 0x0820U;
}

uint16_t pmu_read_vbat_raw(void) {
    ACFG_CLK_CON_CLR = 0xFFFFU;
    CHR_CON10 = (CHR_CON10 & ~0x0070U) | (1U << 4); /* RG_ADCIN_VBAT_EN */

    AUXADC_CON3 = 0x0080U;
    AUXADC_CON3 = 0x0000U;
    AUXADC_CON0 = 0x0000U;
    AUXADC_CON2 = 0x0000U;
    delay_us(50);

    AUXADC_CON1 = 0x0001U; /* immediate channel 0 */
    uint32_t t0 = USCNTI_VAL;
    while ((AUXADC_CON3 & 1U) && (uint32_t)(USCNTI_VAL - t0) < 20000U) {}
    return AUXADC_DAT0 & 0x0FFFU;
}

uint16_t pmu_get_vbat_mv(void) {
    uint32_t raw = pmu_read_vbat_raw() & 0x03FFU;
    return (uint16_t)((raw * 5600UL) / 1023UL);
}

uint8_t pmu_vbat_percent(uint16_t mv) {
    if (mv <= 3450U) return 5U;
    if (mv >= 4180U) return 100U;
    return (uint8_t)(((uint32_t)(mv - 3450U) * 95U) / (4180U - 3450U) + 5U);
}

int pmu_is_charging(void) {
    return (REG16(PMU_BASE + 0x0A00) & (1U << 5)) != 0; /* CHR_CON0 RGS_CHRDET */
}

void pmu_charger_tick(void) {
    if (pmu_is_charging()) {
        /* Enable safe 4.20V CV / 3.30V CC battery charging */
        REG16(PMU_BASE + 0x0A04) = (0x10U << 8) | 0x0003U;
    } else {
        REG16(PMU_BASE + 0x0A04) &= ~0x0003U;
    }
}

void rtc_init(void) {
    RTC_OSC32CON = 0x1A57U; rtc_wait_cbusy();
    RTC_OSC32CON = 0x2B68U; rtc_wait_cbusy();
    RTC_OSC32CON = 0x040FU; rtc_wait_cbusy();
    rtc_unprotect();

    /* Latch baseband power so battery stays powered */
    RTC_BBPU = 0x4300U | 0x0008U | ((RTC_BBPU | 0x0005U) & 0x00FFU);
    rtc_update();

    if ((RTC_CON & 1U) || RTC_POWERKEY1 != 0xA357U || RTC_POWERKEY2 != 0x67D2U) {
        RTC_POWERKEY1 = 0xA357U;
        RTC_POWERKEY2 = 0x67D2U;
        rtc_update();

        RTC_CON = (1U << 1) | (1U << 15); rtc_update();
        RTC_CON = (1U << 1) | (1U << 3);  rtc_update();
        RTC_CON = (1U << 1);              rtc_update();

        RTC_CII_EN = 0U;
        RTC_IRQ_EN = 0U;
        RTC_AL_MASK = 0x007FU;
        rtc_update();
        (void)RTC_IRQ_STA;

        rtc_datetime_t def = { 0, 0, 12, 29, 7, 11, 2026 };
        rtc_set(&def);
    }
}

void rtc_get(rtc_datetime_t *dt) {
    if (!dt) return;
    dt->sec   = (uint8_t)RTC_TC_SEC;
    dt->min   = (uint8_t)RTC_TC_MIN;
    dt->hour  = (uint8_t)RTC_TC_HOU;
    dt->day   = (uint8_t)RTC_TC_DOM;
    dt->dow   = (uint8_t)RTC_TC_DOW;
    dt->month = (uint8_t)RTC_TC_MTH;
    dt->year  = (uint16_t)(RTC_TC_YEA + 2000U);
}

static uint8_t calc_dow(uint8_t d, uint8_t m, uint16_t y) {
    uint32_t a = (14U - m) / 12U;
    uint32_t yy = y - a;
    uint32_t mm = m + 12U * a - 2U;
    uint32_t dow = (7000U + d + yy + yy / 4U - yy / 100U + yy / 400U + (31U * mm) / 12U) % 7U;
    return dow ? (uint8_t)dow : 7U;
}

void rtc_set(const rtc_datetime_t *dt) {
    if (!dt) return;
    rtc_unprotect();
    RTC_TC_SEC = dt->sec % 60U;
    RTC_TC_MIN = dt->min % 60U;
    RTC_TC_HOU = dt->hour % 24U;
    RTC_TC_YEA = (dt->year >= 2000U) ? (uint16_t)(dt->year - 2000U) : 26U;
    RTC_TC_MTH = (dt->month >= 1U && dt->month <= 12U) ? dt->month : 1U;
    RTC_TC_DOW = calc_dow(dt->day ? dt->day : 1U, (uint8_t)RTC_TC_MTH, (uint16_t)(RTC_TC_YEA + 2000U));
    RTC_TC_DOM = (dt->day >= 1U && dt->day <= 31U) ? dt->day : 1U;
    rtc_update();
}

void pmu_power_off(void) {
    /* Wait until user releases power button so it doesn't immediately power back on */
    while (pwrkey_is_pressed()) { delay_ms(20); }
    delay_ms(80);
    rtc_unprotect();
    RTC_BBPU = 0x4300U | ((RTC_BBPU & ~0x0005U) & 0x00FFU);
    rtc_update();
    for (;;) { delay_ms(100); }
}

void pmu_reboot_usbdl(void) {
    STRUP_CON0 |= (1U << 4); /* RG_USBDL_EN */
    CHR_CON10 = (CHR_CON10 | (1U << 15) | (1U << 14)); /* RG_USBDL_SET | RG_USBDL_RST */
    delay_ms(5);
    WDT_MODE = 0x2201U;
    WDT_SWRST = 0x1209U;
    for (;;) {}
}
