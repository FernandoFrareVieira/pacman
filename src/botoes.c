#include "botoes.h"
#include "stm32f4xx.h"
#include "task.h"

#define DEBOUNCE_MS 200U

static QueueHandle_t qBotoes = NULL;
static TickType_t ultimo_tick_a = 0;
static TickType_t ultimo_tick_b = 0;

void Botoes_Init(QueueHandle_t fila_eventos) {
    qBotoes = fila_eventos;

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;

    GPIOA->MODER &= ~((3U << (0U * 2U)) | (3U << (1U * 2U)));
    GPIOA->PUPDR &= ~((3U << (0U * 2U)) | (3U << (1U * 2U)));
    GPIOA->PUPDR |=  ((1U << (0U * 2U)) | (1U << (1U * 2U)));

    SYSCFG->EXTICR[0] &= ~(SYSCFG_EXTICR1_EXTI0 | SYSCFG_EXTICR1_EXTI1);

    EXTI->IMR  |=  (EXTI_IMR_MR0 | EXTI_IMR_MR1);
    EXTI->FTSR |=  (EXTI_FTSR_TR0 | EXTI_FTSR_TR1);
    EXTI->RTSR &= ~(EXTI_RTSR_TR0 | EXTI_RTSR_TR1);
    EXTI->PR    =  (EXTI_PR_PR0 | EXTI_PR_PR1);

    NVIC_SetPriority(EXTI0_IRQn, 6U);
    NVIC_SetPriority(EXTI1_IRQn, 6U);
    NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(EXTI1_IRQn);
}

void EXTI0_IRQHandler(void) {
    if ((EXTI->PR & EXTI_PR_PR0) != 0U) {
        EXTI->PR = EXTI_PR_PR0;
        TickType_t agora = xTaskGetTickCountFromISR();
        if ((agora - ultimo_tick_a) >= pdMS_TO_TICKS(DEBOUNCE_MS)) {
            ultimo_tick_a = agora;
            if (qBotoes != NULL) {
                BotaoEvento_t ev = BOTAO_A;
                BaseType_t woken = pdFALSE;
                xQueueSendFromISR(qBotoes, &ev, &woken);
                portYIELD_FROM_ISR(woken);
            }
        }
    }
}

void EXTI1_IRQHandler(void) {
    if ((EXTI->PR & EXTI_PR_PR1) != 0U) {
        EXTI->PR = EXTI_PR_PR1;
        TickType_t agora = xTaskGetTickCountFromISR();
        if ((agora - ultimo_tick_b) >= pdMS_TO_TICKS(DEBOUNCE_MS)) {
            ultimo_tick_b = agora;
            if (qBotoes != NULL) {
                BotaoEvento_t ev = BOTAO_B;
                BaseType_t woken = pdFALSE;
                xQueueSendFromISR(qBotoes, &ev, &woken);
                portYIELD_FROM_ISR(woken);
            }
        }
    }
}