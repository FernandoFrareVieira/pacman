#ifndef BOTOES_H
#define BOTOES_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"

typedef enum {
    BOTAO_NENHUM = 0,
    BOTAO_A      = 1,
    BOTAO_B      = 2
} BotaoEvento_t;

void Botoes_Init(QueueHandle_t fila_eventos);

#endif