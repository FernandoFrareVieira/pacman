#include "stm32f4xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "clock.h"
#include "jogo.h"

static void vLedTask(void *arg) {
    (void)arg;
    for (;;) {
        GPIOC->ODR ^= (1U << 13U);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

int main(void) {
    Clock_Init_96MHz();

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN;
    GPIOC->MODER &= ~(3U << (13U * 2U));
    GPIOC->MODER |=  (1U << (13U * 2U));

    Jogo_Init();
    xTaskCreate(vLedTask, "LED", 128, NULL, 1, NULL);

    vTaskStartScheduler();
    for (;;) {}
}
