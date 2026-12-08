#include "acelerometro.h"
#include "stm32f4xx.h"
#include "FreeRTOS.h"
#include "task.h"

#define ACEL_ADDR           0x68U
#define ACEL_REG_CONFIG     0x1AU
#define ACEL_REG_ACCEL_CFG  0x1CU
#define ACEL_REG_ACCEL_XOUT 0x3BU
#define ACEL_REG_PWR_MGMT_1 0x6BU
#define ACEL_REG_WHO_AM_I   0x75U

#define I2C_TIMEOUT         50000U

static int32_t offset_x = 0;
static int32_t offset_y = 0;

static void i2c1_init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;

    GPIOB->MODER   &= ~((3U << (6U * 2U)) | (3U << (7U * 2U)));
    GPIOB->MODER   |=  ((2U << (6U * 2U)) | (2U << (7U * 2U)));
    GPIOB->OTYPER  |=  ((1U << 6U) | (1U << 7U));
    GPIOB->OSPEEDR |=  ((3U << (6U * 2U)) | (3U << (7U * 2U)));
    GPIOB->PUPDR   &= ~((3U << (6U * 2U)) | (3U << (7U * 2U)));
    GPIOB->PUPDR   |=  ((1U << (6U * 2U)) | (1U << (7U * 2U)));
    GPIOB->AFR[0]  &= ~((0xFU << (6U * 4U)) | (0xFU << (7U * 4U)));
    GPIOB->AFR[0]  |=  ((4U   << (6U * 4U)) | (4U   << (7U * 4U)));

    I2C1->CR1 |= I2C_CR1_SWRST;
    I2C1->CR1 &= ~I2C_CR1_SWRST;

    I2C1->CR2   = 48U;
    I2C1->CCR   = 240U;
    I2C1->TRISE = 49U;
    I2C1->CR1   = I2C_CR1_PE;
}

static uint8_t i2c1_wait_flag(volatile uint32_t *reg, uint32_t mask, uint8_t set) {
    uint32_t t = I2C_TIMEOUT;
    while (t--) {
        if ((I2C1->SR1 & I2C_SR1_AF) != 0U) {
            I2C1->SR1 &= ~I2C_SR1_AF;
            I2C1->CR1 |= I2C_CR1_STOP;
            return 0U;
        }
        uint8_t state = ((*reg & mask) != 0U) ? 1U : 0U;
        if (state == set) {
            return 1U;
        }
    }
    I2C1->CR1 |= I2C_CR1_STOP;
    return 0U;
}

static uint8_t i2c1_write_reg(uint8_t dev, uint8_t reg, uint8_t val) {
    if (!i2c1_wait_flag(&I2C1->SR2, I2C_SR2_BUSY, 0U)) return 0U;

    I2C1->CR1 |= I2C_CR1_START;
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_SB, 1U)) return 0U;

    I2C1->DR = (uint8_t)(dev << 1);
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_ADDR, 1U)) return 0U;
    (void)I2C1->SR1;
    (void)I2C1->SR2;

    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_TXE, 1U)) return 0U;
    I2C1->DR = reg;

    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_TXE, 1U)) return 0U;
    I2C1->DR = val;

    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_BTF, 1U)) return 0U;
    I2C1->CR1 |= I2C_CR1_STOP;
    return 1U;
}

static uint8_t i2c1_read_reg(uint8_t dev, uint8_t reg, uint8_t *out) {
    if (!i2c1_wait_flag(&I2C1->SR2, I2C_SR2_BUSY, 0U)) return 0U;

    I2C1->CR1 |= I2C_CR1_START;
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_SB, 1U)) return 0U;

    I2C1->DR = (uint8_t)(dev << 1);
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_ADDR, 1U)) return 0U;
    (void)I2C1->SR1;
    (void)I2C1->SR2;

    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_TXE, 1U)) return 0U;
    I2C1->DR = reg;
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_BTF, 1U)) return 0U;

    I2C1->CR1 |= I2C_CR1_START;
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_SB, 1U)) return 0U;

    I2C1->DR = (uint8_t)((dev << 1) | 1U);
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_ADDR, 1U)) return 0U;

    I2C1->CR1 &= ~I2C_CR1_ACK;
    (void)I2C1->SR1;
    (void)I2C1->SR2;
    I2C1->CR1 |= I2C_CR1_STOP;

    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_RXNE, 1U)) return 0U;
    *out = (uint8_t)I2C1->DR;
    return 1U;
}

static uint8_t i2c1_read_6bytes(uint8_t dev, uint8_t start_reg, uint8_t buf[6]) {
    if (!i2c1_wait_flag(&I2C1->SR2, I2C_SR2_BUSY, 0U)) return 0U;

    I2C1->CR1 |= I2C_CR1_START;
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_SB, 1U)) return 0U;

    I2C1->DR = (uint8_t)(dev << 1);
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_ADDR, 1U)) return 0U;
    (void)I2C1->SR1;
    (void)I2C1->SR2;

    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_TXE, 1U)) return 0U;
    I2C1->DR = start_reg;
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_BTF, 1U)) return 0U;

    I2C1->CR1 |= I2C_CR1_ACK;
    I2C1->CR1 |= I2C_CR1_START;
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_SB, 1U)) return 0U;

    I2C1->DR = (uint8_t)((dev << 1) | 1U);
    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_ADDR, 1U)) return 0U;
    (void)I2C1->SR1;
    (void)I2C1->SR2;

    for (uint8_t i = 0; i < 3U; i++) {
        if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_RXNE, 1U)) return 0U;
        buf[i] = (uint8_t)I2C1->DR;
    }

    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_BTF, 1U)) return 0U;
    I2C1->CR1 &= ~I2C_CR1_ACK;
    buf[3] = (uint8_t)I2C1->DR;

    if (!i2c1_wait_flag(&I2C1->SR1, I2C_SR1_BTF, 1U)) return 0U;
    I2C1->CR1 |= I2C_CR1_STOP;
    buf[4] = (uint8_t)I2C1->DR;
    buf[5] = (uint8_t)I2C1->DR;

    return 1U;
}

static float clamp_f(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

uint8_t Acelerometro_Init(void) {
    uint8_t who = 0U;
    i2c1_init();
    vTaskDelay(pdMS_TO_TICKS(50));

    if (!i2c1_read_reg(ACEL_ADDR, ACEL_REG_WHO_AM_I, &who)) {
        return 0U;
    }
    if (who != 0x68U && who != 0x70U && who != 0x98U) {
        return 0U;
    }

    if (!i2c1_write_reg(ACEL_ADDR, ACEL_REG_PWR_MGMT_1, 0x00U)) return 0U;
    vTaskDelay(pdMS_TO_TICKS(20));
    if (!i2c1_write_reg(ACEL_ADDR, ACEL_REG_CONFIG, 0x03U)) return 0U;
    if (!i2c1_write_reg(ACEL_ADDR, ACEL_REG_ACCEL_CFG, 0x00U)) return 0U;

    return 1U;
}

void Acelerometro_Calibrate(void) {
    int32_t sx = 0;
    int32_t sy = 0;
    uint8_t buf[6];
    uint8_t count = 0U;

    for (uint8_t i = 0; i < 32U; i++) {
        if (i2c1_read_6bytes(ACEL_ADDR, ACEL_REG_ACCEL_XOUT, buf)) {
            sx += (int16_t)((buf[0] << 8) | buf[1]);
            sy += (int16_t)((buf[2] << 8) | buf[3]);
            count++;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }

    if (count > 0U) {
        offset_x = sx / count;
        offset_y = sy / count;
    }
}

uint8_t Acelerometro_Read(AcelerometroData_t *data) {
    uint8_t buf[6];

    if (!i2c1_read_6bytes(ACEL_ADDR, ACEL_REG_ACCEL_XOUT, buf)) {
        data->ok = 0U;
        return 0U;
    }

    data->ax = (int16_t)((buf[0] << 8) | buf[1]);
    data->ay = (int16_t)((buf[2] << 8) | buf[3]);
    data->az = (int16_t)((buf[4] << 8) | buf[5]);

    float tx = -(float)(data->ay - offset_y) / 4800.0f;
    float ty = -(float)(data->ax - offset_x) / 4800.0f;

    if (tx > -0.04f && tx < 0.04f) tx = 0.0f;
    if (ty > -0.04f && ty < 0.04f) ty = 0.0f;

    data->tilt_x = clamp_f(tx, -1.0f, 1.0f);
    data->tilt_y = clamp_f(ty, -1.0f, 1.0f);
    data->ok = 1U;
    return 1U;
}