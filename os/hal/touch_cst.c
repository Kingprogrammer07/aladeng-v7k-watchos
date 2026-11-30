#include "touch_cst.h"
#include "mt6261_regs.h"

#define CST_SCL_PIN  43U
#define CST_SDA_PIN  44U
#define CST_RST_PIN  20U
#define CST_INT_PIN  52U
#define CST_I2C_ADDR 0x15U

static void i2c_pin_init(uint32_t pin) {
    gpio_set_mode(pin, 0);
    gpio_dir_in(pin);
    uint32_t m = 1UL << (pin - 32U);
    GPIO_PULLSEL1_SET = m;
    GPIO_PULLEN1_SET = m;
    GPIO_IES1_SET = m;
}

static inline void sda_hi(void) { gpio_dir_in(CST_SDA_PIN); }
static inline void sda_lo(void) { gpio_write(CST_SDA_PIN, 0); gpio_dir_out(CST_SDA_PIN); }
static inline void scl_hi(void) { gpio_dir_in(CST_SCL_PIN); }
static inline void scl_lo(void) { gpio_write(CST_SCL_PIN, 0); gpio_dir_out(CST_SCL_PIN); }

static void i2c_start(void) {
    sda_hi(); scl_hi(); delay_us(4);
    sda_lo(); delay_us(4);
    scl_lo(); delay_us(4);
}

static void i2c_stop(void) {
    sda_lo(); delay_us(4);
    scl_hi(); delay_us(4);
    sda_hi(); delay_us(4);
}

static int i2c_write_byte(uint8_t v) {
    for (int i = 0; i < 8; i++) {
        if (v & 0x80U) sda_hi(); else sda_lo();
        delay_us(3);
        scl_hi(); delay_us(5);
        scl_lo(); delay_us(3);
        v <<= 1;
    }
    sda_hi(); delay_us(3);
    scl_hi(); delay_us(5);
    int ack = (gpio_read(CST_SDA_PIN) == 0);
    scl_lo(); delay_us(3);
    return ack;
}

static uint8_t i2c_read_byte(int send_ack) {
    uint8_t v = 0;
    sda_hi();
    for (int i = 0; i < 8; i++) {
        delay_us(3);
        scl_hi(); delay_us(5);
        v = (uint8_t)((v << 1) | (uint8_t)gpio_read(CST_SDA_PIN));
        scl_lo(); delay_us(3);
    }
    if (send_ack) sda_lo(); else sda_hi();
    delay_us(3);
    scl_hi(); delay_us(5);
    scl_lo(); delay_us(3);
    sda_hi();
    return v;
}

int touch_init(void) {
    i2c_pin_init(CST_SCL_PIN);
    i2c_pin_init(CST_SDA_PIN);

    /* GPIO52 (EINT23) as active-low input with pull-up */
    gpio_set_mode(CST_INT_PIN, 0);
    gpio_dir_in(CST_INT_PIN);
    GPIO_RESEN1_SET = (1UL << (CST_INT_PIN - 32U));
    GPIO_PUPD1_CLR = (1UL << (CST_INT_PIN - 32U));

    /* Reset CST716 on GPIO20 */
    gpio_set_mode(CST_RST_PIN, 0);
    gpio_dir_out(CST_RST_PIN);
    gpio_write(CST_RST_PIN, 0);
    delay_ms(10);
    gpio_write(CST_RST_PIN, 1);
    delay_ms(50);

    i2c_start();
    int ok = i2c_write_byte((uint8_t)(CST_I2C_ADDR << 1));
    i2c_stop();
    return ok;
}

int touch_irq_active(void) {
    return gpio_read(CST_INT_PIN) == 0;
}

int touch_read(touch_point_t *pt) {
    if (!pt) return 0;
    uint8_t buf[6];

    i2c_start();
    if (!i2c_write_byte((uint8_t)(CST_I2C_ADDR << 1)) || !i2c_write_byte(0x01U)) {
        i2c_stop();
        return 0;
    }
    i2c_start();
    if (!i2c_write_byte((uint8_t)((CST_I2C_ADDR << 1) | 1U))) {
        i2c_stop();
        return 0;
    }
    for (int i = 0; i < 6; i++) {
        buf[i] = i2c_read_byte(i < 5);
    }
    i2c_stop();

    pt->gesture = buf[0];
    pt->points = buf[1] & 0x0FU;
    pt->event = (uint8_t)(buf[2] >> 6);
    pt->x = (uint16_t)(((uint16_t)(buf[2] & 0x0FU) << 8) | buf[3]);
    pt->y = (uint16_t)(((uint16_t)(buf[4] & 0x0FU) << 8) | buf[5]);
    return 1;
}
