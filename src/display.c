#include "display.h"
#include "stm32f4xx.h"
#include "FreeRTOS.h"
#include "task.h"

#define DC_CMD()    (GPIOB->BSRR = (1U << (0U + 16U)))
#define DC_DATA()   (GPIOB->BSRR = (1U << 0U))
#define RES_LOW()   (GPIOB->BSRR = (1U << (1U + 16U)))
#define RES_HIGH()  (GPIOB->BSRR = (1U << 1U))
#define BLK_ON()    (GPIOB->BSRR = (1U << 10U))
#define BLK_OFF()   (GPIOB->BSRR = (1U << (10U + 16U)))

static inline void spi1_send_byte(uint8_t byte) {
    while ((SPI1->SR & SPI_SR_TXE) == 0U) {}
    *(volatile uint8_t *)&SPI1->DR = byte;
}

static inline void spi1_wait_idle(void) {
    while ((SPI1->SR & SPI_SR_TXE) == 0U) {}
    while ((SPI1->SR & SPI_SR_BSY) != 0U) {}
}

static void display_write_cmd(uint8_t cmd) {
    spi1_wait_idle();
    DC_CMD();
    spi1_send_byte(cmd);
    spi1_wait_idle();
}

static void display_write_data(uint8_t data) {
    DC_DATA();
    spi1_send_byte(data);
    spi1_wait_idle();
}

static void display_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    display_write_cmd(0x2AU);
    DC_DATA();
    spi1_send_byte((uint8_t)(x0 >> 8));
    spi1_send_byte((uint8_t)(x0 & 0xFFU));
    spi1_send_byte((uint8_t)(x1 >> 8));
    spi1_send_byte((uint8_t)(x1 & 0xFFU));
    spi1_wait_idle();

    display_write_cmd(0x2BU);
    DC_DATA();
    spi1_send_byte((uint8_t)(y0 >> 8));
    spi1_send_byte((uint8_t)(y0 & 0xFFU));
    spi1_send_byte((uint8_t)(y1 >> 8));
    spi1_send_byte((uint8_t)(y1 & 0xFFU));
    spi1_wait_idle();

    display_write_cmd(0x2CU);
}

static void display_spi_gpio_init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN;
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;

    GPIOA->MODER   &= ~((3U << (5U * 2U)) | (3U << (7U * 2U)));
    GPIOA->MODER   |=  ((2U << (5U * 2U)) | (2U << (7U * 2U)));
    GPIOA->AFR[0]  &= ~((0xFU << (5U * 4U)) | (0xFU << (7U * 4U)));
    GPIOA->AFR[0]  |=  ((5U   << (5U * 4U)) | (5U   << (7U * 4U)));
    GPIOA->OSPEEDR |=  ((3U << (5U * 2U)) | (3U << (7U * 2U)));

    GPIOB->MODER   &= ~((3U << (0U * 2U)) | (3U << (1U * 2U)) | (3U << (10U * 2U)));
    GPIOB->MODER   |=  ((1U << (0U * 2U)) | (1U << (1U * 2U)) | (1U << (10U * 2U)));
    GPIOB->OSPEEDR |=  ((3U << (0U * 2U)) | (2U << (1U * 2U)));

    BLK_OFF();
    RES_HIGH();
    DC_DATA();

    SPI1->CR1 = 0U;
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_CPOL | SPI_CR1_CPHA |
                SPI_CR1_SSM  | SPI_CR1_SSI  | SPI_CR1_BR_1;

    SPI1->CR1 |= SPI_CR1_SPE;
}

void Display_Init(void) {
    display_spi_gpio_init();

    RES_LOW();
    vTaskDelay(pdMS_TO_TICKS(20));
    RES_HIGH();
    vTaskDelay(pdMS_TO_TICKS(120));

    display_write_cmd(0x01U);              
    vTaskDelay(pdMS_TO_TICKS(150));

    display_write_cmd(0x11U);               
    vTaskDelay(pdMS_TO_TICKS(120));

    display_write_cmd(0x3AU);               
    display_write_data(0x55U);             

    display_write_cmd(0x36U);              
    display_write_data(0x00U);              

    display_write_cmd(0x21U);              

    display_write_cmd(0x13U);              
    vTaskDelay(pdMS_TO_TICKS(10));

    display_write_cmd(0x29U);              
    vTaskDelay(pdMS_TO_TICKS(20));

    Display_FillScreen(COLOR_BLACK);
    BLK_ON();                             
}

void Display_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
    if (x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT || w == 0U || h == 0U) {
        return;
    }
    if ((uint32_t)x + w > DISPLAY_WIDTH) {
        w = DISPLAY_WIDTH - x;
    }
    if ((uint32_t)y + h > DISPLAY_HEIGHT) {
        h = DISPLAY_HEIGHT - y;
    }

    display_set_window(x, y, (uint16_t)(x + w - 1U), (uint16_t)(y + h - 1U));

    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFFU);
    uint32_t total = (uint32_t)w * (uint32_t)h;

    DC_DATA();
    for (uint32_t i = 0; i < total; i++) {
        spi1_send_byte(hi);
        spi1_send_byte(lo);
    }
    spi1_wait_idle();
}

void Display_FillScreen(uint16_t color) {
    Display_FillRect(0U, 0U, DISPLAY_WIDTH, DISPLAY_HEIGHT, color);
}

void Display_FillCircle(int16_t cx, int16_t cy, int16_t r, uint16_t color) {
    for (int16_t dy = -r; dy <= r; dy++) {
        int16_t py = (int16_t)(cy + dy);
        if (py < 0 || py >= (int16_t)DISPLAY_HEIGHT) {
            continue;
        }
        int16_t dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r) {
            dx++;
        }
        int16_t x0 = (int16_t)(cx - dx);
        int16_t x1 = (int16_t)(cx + dx);
        if (x0 < 0) x0 = 0;
        if (x1 >= (int16_t)DISPLAY_WIDTH) x1 = (int16_t)DISPLAY_WIDTH - 1;
        if (x1 >= x0) {
            Display_FillRect((uint16_t)x0, (uint16_t)py, (uint16_t)(x1 - x0 + 1), 1U, color);
        }
    }
}