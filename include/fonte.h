#ifndef FONTE_H
#define FONTE_H

#include <stdint.h>

void Fonte_DesenharChar(uint16_t x, uint16_t y, char c, uint16_t cor, uint16_t fundo, uint8_t escala);
void Fonte_DesenharTexto(uint16_t x, uint16_t y, const char *texto, uint16_t cor, uint16_t fundo, uint8_t escala);
void Fonte_DesenharNumero(uint16_t x, uint16_t y, uint32_t valor, uint8_t digitos, uint16_t cor, uint16_t fundo, uint8_t escala);

#endif
