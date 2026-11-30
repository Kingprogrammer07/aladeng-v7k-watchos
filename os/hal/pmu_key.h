#ifndef PMU_KEY_H
#define PMU_KEY_H

#include <stdint.h>

typedef struct {
    uint8_t sec;
    uint8_t min;
    uint8_t hour;
    uint8_t day;
    uint8_t dow;
    uint8_t month;
    uint16_t year;
} rtc_datetime_t;

void pmu_init(void);
int pwrkey_is_pressed(void);
uint16_t pmu_read_vbat_raw(void);
uint16_t pmu_get_vbat_mv(void);
uint8_t pmu_vbat_percent(uint16_t mv);
int pmu_is_charging(void);
void pmu_charger_tick(void);
void pmu_vibr_ms(uint16_t ms);
void pmu_power_off(void);
void pmu_reboot_usbdl(void) __attribute__((noreturn));

void rtc_init(void);
void rtc_get(rtc_datetime_t *dt);
void rtc_set(const rtc_datetime_t *dt);

#endif
