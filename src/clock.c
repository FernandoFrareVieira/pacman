#include "clock.h"
#include "stm32f4xx.h"

void Clock_Init_96MHz(void) {
    // Habilita a unidade de ponto flutuante (FPU) para contas com float
    SCB->CPACR |= (3UL << 20) | (3UL << 22);

    // Liga o clock do controlador de energia
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_VOS;

    // Liga o cristal externo HSE (25 MHz) e aguarda
    RCC->CR |= RCC_CR_HSEON;
    while ((RCC->CR & RCC_CR_HSERDY) == 0U) {}

    // Configura memória Flash
    FLASH->ACR = FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_3WS;

    // Configura o PLL
    RCC->PLLCFGR = (25U  << RCC_PLLCFGR_PLLM_Pos) |
                   (192U << RCC_PLLCFGR_PLLN_Pos) |
                   (0U   << RCC_PLLCFGR_PLLP_Pos) |
                   RCC_PLLCFGR_PLLSRC_HSE         |
                   (4U   << RCC_PLLCFGR_PLLQ_Pos);

    // Liga o PLL e aguarda 
    RCC->CR |= RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) == 0U) {}

    //  Configura divisores dos barramentos
    RCC->CFGR &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 | RCC_CFGR_SW);
    RCC->CFGR |= RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV1;

    // Troca a fonte de clock principal para o PLL e aguarda
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}

    // Atualiza a variável global que o FreeRTOS usa para calcular os ticks 
    SystemCoreClock = 96000000U;
}