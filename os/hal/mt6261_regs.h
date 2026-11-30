#ifndef MT6261_REGS_H
#define MT6261_REGS_H

#include <stdint.h>

#define REG16(addr) (*(volatile uint16_t *)(addr))
#define REG32(addr) (*(volatile uint32_t *)(addr))

/* Bases */
#define CONFIG_BASE     0xA0010000UL
#define GPIO_BASE       0xA0020000UL
#define RGU_BASE        0xA0030000UL
#define MIXED_BASE      0xA0170000UL
#define TOPSM_BASE      0xA0180000UL
#define LCDIF_BASE      0xA0450000UL
#define PMU_BASE        0xA0700000UL
#define RTC_BASE        0xA0710000UL
#define ANA_CFGSYS_BASE 0xA0730000UL
#define AUXADC_BASE     0xA0790000UL

/* Watchdog / Reset */
#define WDT_MODE        REG16(RGU_BASE + 0x0000)
#define WDT_SWRST       REG16(RGU_BASE + 0x001C)

/* 1 MHz Microsecond Timer (TOPSM) */
#define USCNT_CON       REG32(TOPSM_BASE + 0x0080)
#define USCNTI_VAL      REG32(TOPSM_BASE + 0x0088)

/* Power Down Control */
#define CNFG_PDN_CON0_CLR REG16(CONFIG_BASE + 0x0320)
#define CNFG_PDN_CON1_CLR REG16(CONFIG_BASE + 0x0324)
#define CNFG_PDN_CON2_CLR REG16(CONFIG_BASE + 0x0328)
#define PD_LCD_BIT      (1U << 0)
#define PD_SLCD_BIT     (1U << 7)

/* PLL / Clocks */
#define PLL_CLK_CONDC   REG32(CONFIG_BASE + 0x0108)
#define PLL_CLK_CONDH   REG32(CONFIG_BASE + 0x011C)
#define PLL_PLL_CON2    REG16(MIXED_BASE + 0x0048)
#define PLL_PLL_CON3    REG16(MIXED_BASE + 0x004C)
#define PLL_PLL_CON4    REG16(MIXED_BASE + 0x0050)
#define PLL_MPLL_CON0   REG16(MIXED_BASE + 0x0100)
#define PLL_MPLL_CON1   REG16(MIXED_BASE + 0x0104)
#define PLL_UPLL_CON0   REG16(MIXED_BASE + 0x0140)
#define PLL_MDDS_CON0   REG16(MIXED_BASE + 0x0640)
#define PLL_PLLTD_CON0  REG16(MIXED_BASE + 0x0700)

/* GPIO */
#define GPIO_DIR0_SET   REG32(GPIO_BASE + 0x0004)
#define GPIO_DIR0_CLR   REG32(GPIO_BASE + 0x0008)
#define GPIO_DIR1_SET   REG32(GPIO_BASE + 0x0014)
#define GPIO_DIR1_CLR   REG32(GPIO_BASE + 0x0018)
#define GPIO_PULLEN0_SET REG32(GPIO_BASE + 0x0104)
#define GPIO_PULLEN1_SET REG32(GPIO_BASE + 0x0114)
#define GPIO_DOUT0_SET  REG32(GPIO_BASE + 0x0304)
#define GPIO_DOUT0_CLR  REG32(GPIO_BASE + 0x0308)
#define GPIO_DOUT1_SET  REG32(GPIO_BASE + 0x0314)
#define GPIO_DOUT1_CLR  REG32(GPIO_BASE + 0x0318)
#define GPIO_DIN0       REG32(GPIO_BASE + 0x0400)
#define GPIO_DIN1       REG32(GPIO_BASE + 0x0410)
#define GPIO_PULLSEL0_SET REG32(GPIO_BASE + 0x0504)
#define GPIO_PULLSEL1_SET REG32(GPIO_BASE + 0x0514)
#define GPIO_IES0_SET   REG32(GPIO_BASE + 0x0904)
#define GPIO_IES1_SET   REG32(GPIO_BASE + 0x0914)
#define GPIO_PUPD1_SET  REG32(GPIO_BASE + 0x0A14)
#define GPIO_PUPD1_CLR  REG32(GPIO_BASE + 0x0A18)
#define GPIO_RESEN1_SET REG32(GPIO_BASE + 0x0B14)
#define GPIO_RESEN1_CLR REG32(GPIO_BASE + 0x0B18)
#define GPIO_MODE(idx)  REG32(GPIO_BASE + 0x0C00 + 0x10U * (idx))

/* LCDIF */
#define LCDIF_STA       REG16(LCDIF_BASE + 0x0000)
#define LCDIF_INTEN     REG16(LCDIF_BASE + 0x0004)
#define LCDIF_INTSTA    REG16(LCDIF_BASE + 0x0008)
#define LCDIF_START     REG16(LCDIF_BASE + 0x000C)
#define LCDIF_RSTB      REG16(LCDIF_BASE + 0x0010)
#define LCDIF_SIF_PIX_CON REG32(LCDIF_BASE + 0x0018)
#define LCDIF_SIF0_TIMING REG32(LCDIF_BASE + 0x001C)
#define LCDIF_SIF_CON   REG32(LCDIF_BASE + 0x0028)
#define LCDIF_GMCCON    REG32(LCDIF_BASE + 0x0054)
#define LCDIF_WROICON   REG32(LCDIF_BASE + 0x0080)
#define LCDIF_WROIOFS   REG32(LCDIF_BASE + 0x0084)
#define LCDIF_WROICADD  REG32(LCDIF_BASE + 0x0088)
#define LCDIF_WROIDADD  REG32(LCDIF_BASE + 0x008C)
#define LCDIF_WROISIZE  REG32(LCDIF_BASE + 0x0090)
#define LCDIF_WROI_BGCLR REG32(LCDIF_BASE + 0x009C)
#define LCDIF_LCON(n)   REG32(LCDIF_BASE + 0x00B0 + 0x30U * (n))
#define LCDIF_LKEY(n)   REG32(LCDIF_BASE + 0x00B4 + 0x30U * (n))
#define LCDIF_LOFFS(n)  REG32(LCDIF_BASE + 0x00B8 + 0x30U * (n))
#define LCDIF_LADD(n)   REG32(LCDIF_BASE + 0x00BC + 0x30U * (n))
#define LCDIF_LSIZE(n)  REG32(LCDIF_BASE + 0x00C0 + 0x30U * (n))
#define LCDIF_LSCRL(n)  REG32(LCDIF_BASE + 0x00C4 + 0x30U * (n))
#define LCDIF_LMOFS(n)  REG32(LCDIF_BASE + 0x00C8 + 0x30U * (n))
#define LCDIF_LPITCH(n) REG16(LCDIF_BASE + 0x00CC + 0x30U * (n))
#define LCDIF_ULTRA_CTRL REG16(LCDIF_BASE + 0x0240)
#define LCDIF_SCMD0     REG16(LCDIF_BASE + 0x0F80)
#define LCDIF_SDAT0     REG16(LCDIF_BASE + 0x0F90)
#define CACHE_OP        REG32(0xA0530004UL)

/* PMU / Backlight / Power Key */
#define ACFG_CLK_CON_CLR REG16(ANA_CFGSYS_BASE + 0x0010)
#define STRUP_CON0      REG16(PMU_BASE + 0x0A80)
#define CHR_CON10       REG16(PMU_BASE + 0x0A28)
#define ISINKS_CON0     REG16(PMU_BASE + 0x0C00)
#define ISINK0_CON0     REG16(PMU_BASE + 0x0C10)
#define ISINK1_CON0     REG16(PMU_BASE + 0x0C20)
#define KPLED_CON0      REG16(PMU_BASE + 0x0C80)
#define VIO28_CON0      REG16(PMU_BASE + 0x0150)

static inline void delay_us(uint32_t us) {
    uint32_t start = USCNTI_VAL;
    while ((uint32_t)(USCNTI_VAL - start) < us) {}
}

static inline void delay_ms(uint32_t ms) {
    while (ms--) delay_us(1000);
}

static inline void gpio_set_mode(uint32_t pin, uint32_t mode) {
    uint32_t idx = (pin >> 3) & 7U;
    uint32_t pos = (pin & 7U) << 2;
    GPIO_MODE(idx) = (GPIO_MODE(idx) & ~(0xFUL << pos)) | ((mode & 0xFUL) << pos);
}

static inline void gpio_dir_out(uint32_t pin) {
    if (pin < 32) GPIO_DIR0_SET = (1UL << pin);
    else GPIO_DIR1_SET = (1UL << (pin - 32));
}

static inline void gpio_dir_in(uint32_t pin) {
    if (pin < 32) GPIO_DIR0_CLR = (1UL << pin);
    else GPIO_DIR1_CLR = (1UL << (pin - 32));
}

static inline void gpio_write(uint32_t pin, int val) {
    if (pin < 32) {
        if (val) GPIO_DOUT0_SET = (1UL << pin);
        else GPIO_DOUT0_CLR = (1UL << pin);
    } else {
        if (val) GPIO_DOUT1_SET = (1UL << (pin - 32));
        else GPIO_DOUT1_CLR = (1UL << (pin - 32));
    }
}

static inline int gpio_read(uint32_t pin) {
    if (pin < 32) return (GPIO_DIN0 >> pin) & 1U;
    return (GPIO_DIN1 >> (pin - 32)) & 1U;
}

#endif
