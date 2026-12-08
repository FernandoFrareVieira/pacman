#include "mapas.h"

static const uint8_t MAPA_NIVEL_1[MAPA_LINHAS][MAPA_COLS] = {
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {1, 3, 2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 3, 1},
    {1, 2, 1, 1, 2, 1, 2, 1, 2, 1, 2, 1, 1, 2, 1},
    {1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1},
    {1, 2, 1, 1, 2, 1, 1, 0, 1, 1, 2, 1, 1, 2, 1},
    {1, 2, 2, 2, 2, 1, 0, 0, 0, 1, 2, 2, 2, 2, 1},
    {1, 1, 1, 2, 1, 1, 0, 0, 0, 1, 1, 2, 1, 1, 1},
    {1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1},
    {1, 2, 1, 1, 2, 1, 1, 1, 1, 1, 2, 1, 1, 2, 1},
    {1, 2, 2, 1, 2, 2, 2, 0, 2, 2, 2, 1, 2, 2, 1},
    {1, 1, 2, 1, 1, 1, 2, 1, 2, 1, 1, 1, 2, 1, 1},
    {1, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}
};

static const uint8_t MAPA_NIVEL_2[MAPA_LINHAS][MAPA_COLS] = {
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {1, 3, 2, 2, 1, 2, 2, 2, 2, 2, 1, 2, 2, 3, 1},
    {1, 2, 1, 2, 1, 2, 1, 1, 1, 2, 1, 2, 1, 2, 1},
    {1, 2, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 2, 1},
    {1, 2, 1, 1, 1, 2, 1, 0, 1, 2, 1, 1, 1, 2, 1},
    {1, 2, 2, 2, 2, 2, 1, 0, 1, 2, 2, 2, 2, 2, 1},
    {1, 2, 1, 1, 1, 2, 0, 0, 0, 2, 1, 1, 1, 2, 1},
    {1, 2, 2, 2, 1, 2, 1, 1, 1, 2, 1, 2, 2, 2, 1},
    {1, 1, 1, 2, 1, 2, 1, 1, 1, 2, 1, 2, 1, 1, 1},
    {1, 2, 2, 2, 2, 2, 2, 0, 2, 2, 2, 2, 2, 2, 1},
    {1, 2, 1, 1, 1, 1, 2, 1, 2, 1, 1, 1, 1, 2, 1},
    {1, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}
};

void Mapas_Carregar(uint8_t nivel, uint8_t destino[MAPA_LINHAS][MAPA_COLS], uint16_t *total_pastilhas) {
    const uint8_t (*origem)[MAPA_COLS] = (nivel >= 2U) ? MAPA_NIVEL_2 : MAPA_NIVEL_1;
    uint16_t cont = 0U;

    for (uint8_t l = 0U; l < MAPA_LINHAS; l++) {
        for (uint8_t c = 0U; c < MAPA_COLS; c++) {
            uint8_t t = origem[l][c];
            destino[l][c] = t;
            if (t == TILE_PASTILHA || t == TILE_SUPER) {
                cont++;
            }
        }
    }

    if (total_pastilhas != 0) {
        *total_pastilhas = cont;
    }
}

uint8_t Mapas_EhParede(const uint8_t mapa[MAPA_LINHAS][MAPA_COLS], int16_t col, int16_t lin) {
    if (col < 0 || col >= (int16_t)MAPA_COLS || lin < 0 || lin >= (int16_t)MAPA_LINHAS) {
        return 1U;
    }
    return (mapa[lin][col] == TILE_PAREDE) ? 1U : 0U;
}
