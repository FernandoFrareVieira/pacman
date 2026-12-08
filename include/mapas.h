#ifndef MAPAS_H
#define MAPAS_H

#include <stdint.h>

#define MAPA_COLS       15U
#define MAPA_LINHAS     13U
#define TILE_TAM        16U
#define HUD_ALTURA      28U
#define NUM_NIVEIS      2U

#define TILE_VAZIO      0U
#define TILE_PAREDE     1U
#define TILE_PASTILHA   2U
#define TILE_SUPER      3U

void Mapas_Carregar(uint8_t nivel, uint8_t destino[MAPA_LINHAS][MAPA_COLS], uint16_t *total_pastilhas);
uint8_t Mapas_EhParede(const uint8_t mapa[MAPA_LINHAS][MAPA_COLS], int16_t col, int16_t lin);

#endif
