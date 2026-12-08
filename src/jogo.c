#include "jogo.h"
#include "mapas.h"
#include "display.h"
#include "fonte.h"
#include "acelerometro.h"
#include "botoes.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#define MAX_FANTASMAS       3U
#define PACMAN_RAIO         6
#define PACMAN_COL_RAIO     5.0f
#define FANTASMA_RAIO       6
#define FANTASMA_COL_RAIO   5.0f
#define VIDAS_INICIAIS      3U
#define TEMPO_NIVEL_1_S     90U
#define TEMPO_NIVEL_2_S     75U
#define POWER_DURACAO_MS    6000U
#define INVULN_DURACAO_MS   1800U
#define TRANSICAO_MS        2200U

typedef enum {
    ESTADO_MENU = 0,
    ESTADO_JOGO,
    ESTADO_PAUSA,
    ESTADO_PROXIMO_NIVEL,
    ESTADO_VITORIA,
    ESTADO_DERROTA
} EstadoJogo_t;

typedef enum {
    DIR_DIREITA = 0,
    DIR_ESQUERDA,
    DIR_CIMA,
    DIR_BAIXO
} Direcao_t;

typedef struct {
    float x;
    float y;
    float vx;
    float vy;
    Direcao_t dir;
    uint8_t boca_aberta;
} PacMan_t;

typedef struct {
    float x;
    float y;
    int8_t dir_x;
    int8_t dir_y;
    uint16_t cor;
    uint8_t ativo;
} Fantasma_t;

typedef struct {
    EstadoJogo_t estado;
    uint8_t nivel;
    uint8_t opcao_menu;
    uint8_t vidas;
    uint32_t pontuacao;
    uint16_t pastilhas_restantes;
    uint16_t tempo_restante_s;
    uint16_t acumulador_ms;
    uint16_t power_ms;
    uint16_t invuln_ms;
    uint16_t transicao_ms;
    uint8_t mapa[MAPA_LINHAS][MAPA_COLS];
    PacMan_t pacman;
    Fantasma_t fantasmas[MAX_FANTASMAS];
    uint8_t redesenhar_tudo;
} JogoEstado_t;

static JogoEstado_t gJogo;
static JogoEstado_t gSnapshot;

static SemaphoreHandle_t xMutexJogo;
static SemaphoreHandle_t xSemRender;
static QueueHandle_t qAcel;
static QueueHandle_t qBotoes;
static volatile uint8_t gRecalibrarAcel = 0U;

static float abs_f(float v) {
    return (v < 0.0f) ? -v : v;
}

static float clamp_f(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float centro_tile_x(uint8_t col) {
    return (float)(col * TILE_TAM + (TILE_TAM / 2U));
}

static float centro_tile_y(uint8_t lin) {
    return (float)(HUD_ALTURA + lin * TILE_TAM + (TILE_TAM / 2U));
}

static int16_t px_para_col(float x) {
    if (x < 0.0f) return -1;
    return (int16_t)(x / (float)TILE_TAM);
}

static int16_t px_para_lin(float y) {
    float dy = y - (float)HUD_ALTURA;
    if (dy < 0.0f) return -1;
    return (int16_t)(dy / (float)TILE_TAM);
}

static uint8_t colide_parede(const uint8_t mapa[MAPA_LINHAS][MAPA_COLS], float x, float y, float raio) {
    int16_t c0 = px_para_col(x - raio);
    int16_t c1 = px_para_col(x + raio);
    int16_t l0 = px_para_lin(y - raio);
    int16_t l1 = px_para_lin(y + raio);

    if (Mapas_EhParede(mapa, c0, l0)) return 1U;
    if (Mapas_EhParede(mapa, c1, l0)) return 1U;
    if (Mapas_EhParede(mapa, c0, l1)) return 1U;
    if (Mapas_EhParede(mapa, c1, l1)) return 1U;
    return 0U;
}

static void reposicionar_entidades(JogoEstado_t *j) {
    j->pacman.x = centro_tile_x(7U);
    j->pacman.y = centro_tile_y(9U);
    j->pacman.vx = 0.0f;
    j->pacman.vy = 0.0f;
    j->pacman.dir = DIR_DIREITA;
    j->pacman.boca_aberta = 1U;

    j->fantasmas[0].x = centro_tile_x(7U);
    j->fantasmas[0].y = centro_tile_y(5U);
    j->fantasmas[0].dir_x = 0;
    j->fantasmas[0].dir_y = -1;
    j->fantasmas[0].cor = COLOR_RED;
    j->fantasmas[0].ativo = 1U;

    j->fantasmas[1].x = centro_tile_x(6U);
    j->fantasmas[1].y = centro_tile_y(6U);
    j->fantasmas[1].dir_x = 1;
    j->fantasmas[1].dir_y = 0;
    j->fantasmas[1].cor = COLOR_CYAN;
    j->fantasmas[1].ativo = 1U;

    j->fantasmas[2].x = centro_tile_x(8U);
    j->fantasmas[2].y = centro_tile_y(6U);
    j->fantasmas[2].dir_x = -1;
    j->fantasmas[2].dir_y = 0;
    j->fantasmas[2].cor = COLOR_MAGENTA;
    j->fantasmas[2].ativo = (j->nivel >= 2U) ? 1U : 0U;
}

static void preparar_nivel(JogoEstado_t *j, uint8_t nivel, uint8_t zerar_placar) {
    j->nivel = nivel;
    if (zerar_placar) {
        j->pontuacao = 0U;
        j->vidas = VIDAS_INICIAIS;
    }
    j->tempo_restante_s = (nivel >= 2U) ? TEMPO_NIVEL_2_S : TEMPO_NIVEL_1_S;
    j->acumulador_ms = 0U;
    j->power_ms = 0U;
    j->invuln_ms = 0U;
    j->transicao_ms = 0U;
    Mapas_Carregar(nivel, j->mapa, &j->pastilhas_restantes);
    reposicionar_entidades(j);
    j->redesenhar_tudo = 1U;
}

static void desenhar_tile(const uint8_t mapa[MAPA_LINHAS][MAPA_COLS], uint8_t col, uint8_t lin) {
    uint16_t px = (uint16_t)(col * TILE_TAM);
    uint16_t py = (uint16_t)(HUD_ALTURA + lin * TILE_TAM);
    uint8_t t = mapa[lin][col];

    if (t == TILE_PAREDE) {
        Display_FillRect(px, py, TILE_TAM, TILE_TAM, COLOR_BLUE);
        Display_FillRect((uint16_t)(px + 2U), (uint16_t)(py + 2U), TILE_TAM - 4U, TILE_TAM - 4U, COLOR_NAVY);
    } else {
        Display_FillRect(px, py, TILE_TAM, TILE_TAM, COLOR_BLACK);
        if (t == TILE_PASTILHA) {
            Display_FillRect((uint16_t)(px + 6U), (uint16_t)(py + 6U), 4U, 4U, COLOR_WHITE);
        } else if (t == TILE_SUPER) {
            Display_FillCircle((int16_t)(px + 8U), (int16_t)(py + 8U), 4, COLOR_ORANGE);
        }
    }
}

static void restaurar_area_tiles(const uint8_t mapa[MAPA_LINHAS][MAPA_COLS], int16_t cx, int16_t cy, int16_t r) {
    int16_t c0 = px_para_col((float)(cx - r - 2));
    int16_t c1 = px_para_col((float)(cx + r + 2));
    int16_t l0 = px_para_lin((float)(cy - r - 2));
    int16_t l1 = px_para_lin((float)(cy + r + 2));

    if (c0 < 0) c0 = 0;
    if (l0 < 0) l0 = 0;
    if (c1 >= (int16_t)MAPA_COLS) c1 = (int16_t)MAPA_COLS - 1;
    if (l1 >= (int16_t)MAPA_LINHAS) l1 = (int16_t)MAPA_LINHAS - 1;

    for (int16_t l = l0; l <= l1; l++) {
        for (int16_t c = c0; c <= c1; c++) {
            desenhar_tile(mapa, (uint8_t)c, (uint8_t)l);
        }
    }
}

static void desenhar_pacman_sprite(int16_t cx, int16_t cy, Direcao_t dir, uint8_t boca_aberta, uint8_t piscando) {
    if (piscando) {
        return;
    }
    Display_FillCircle(cx, cy, PACMAN_RAIO, COLOR_YELLOW);

    if (boca_aberta) {
        for (int16_t d = 0; d <= PACMAN_RAIO; d++) {
            int16_t h = (int16_t)((d * 4) / PACMAN_RAIO);
            if (dir == DIR_DIREITA) {
                Display_FillRect((uint16_t)(cx + d), (uint16_t)(cy - h), 1U, (uint16_t)(2 * h + 1), COLOR_BLACK);
            } else if (dir == DIR_ESQUERDA) {
                Display_FillRect((uint16_t)(cx - d), (uint16_t)(cy - h), 1U, (uint16_t)(2 * h + 1), COLOR_BLACK);
            } else if (dir == DIR_CIMA) {
                Display_FillRect((uint16_t)(cx - h), (uint16_t)(cy - d), (uint16_t)(2 * h + 1), 1U, COLOR_BLACK);
            } else {
                Display_FillRect((uint16_t)(cx - h), (uint16_t)(cy + d), (uint16_t)(2 * h + 1), 1U, COLOR_BLACK);
            }
        }
    }
}

static void desenhar_fantasma_sprite(int16_t cx, int16_t cy, uint16_t cor, uint8_t assustado, uint8_t alerta) {
    uint16_t cor_corpo = cor;
    if (assustado) {
        cor_corpo = alerta ? COLOR_WHITE : COLOR_BLUE;
    }

    Display_FillCircle(cx, (int16_t)(cy - 1), FANTASMA_RAIO - 1, cor_corpo);
    Display_FillRect((uint16_t)(cx - (FANTASMA_RAIO - 1)), (uint16_t)(cy - 1),
                     (uint16_t)(2 * (FANTASMA_RAIO - 1) + 1), (uint16_t)FANTASMA_RAIO, cor_corpo);

    uint16_t cor_olho = assustado ? COLOR_YELLOW : COLOR_WHITE;
    Display_FillRect((uint16_t)(cx - 4), (uint16_t)(cy - 3), 3U, 3U, cor_olho);
    Display_FillRect((uint16_t)(cx + 1), (uint16_t)(cy - 3), 3U, 3U, cor_olho);
    if (!assustado) {
        Display_FillRect((uint16_t)(cx - 3), (uint16_t)(cy - 2), 1U, 2U, COLOR_BLACK);
        Display_FillRect((uint16_t)(cx + 2), (uint16_t)(cy - 2), 1U, 2U, COLOR_BLACK);
    }
}

static void desenhar_hud(const JogoEstado_t *s, uint8_t completo) {
    if (completo) {
        Display_FillRect(0U, 0U, DISPLAY_WIDTH, HUD_ALTURA, COLOR_BLACK);
        Display_FillRect(0U, HUD_ALTURA - 2U, DISPLAY_WIDTH, 2U, COLOR_BLUE);
        Fonte_DesenharTexto(4U, 10U, "PTS:", COLOR_YELLOW, COLOR_BLACK, 1U);
        Fonte_DesenharTexto(64U, 10U, "NV:", COLOR_CYAN, COLOR_BLACK, 1U);
        Fonte_DesenharTexto(102U, 10U, "T:", COLOR_WHITE, COLOR_BLACK, 1U);
        Fonte_DesenharTexto(144U, 10U, "VIDAS:", COLOR_RED, COLOR_BLACK, 1U);
    }

    Fonte_DesenharNumero(28U, 10U, s->pontuacao, 4U, COLOR_WHITE, COLOR_BLACK, 1U);
    Fonte_DesenharNumero(82U, 10U, s->nivel, 1U, COLOR_CYAN, COLOR_BLACK, 1U);
    Fonte_DesenharNumero(114U, 10U, s->tempo_restante_s, 2U,
                         (s->tempo_restante_s <= 15U) ? COLOR_RED : COLOR_GREEN, COLOR_BLACK, 1U);

    Display_FillRect(184U, 6U, 54U, 14U, COLOR_BLACK);
    for (uint8_t i = 0U; i < s->vidas; i++) {
        Display_FillCircle((int16_t)(192U + i * 16U), 13, 5, COLOR_YELLOW);
    }
}

static void desenhar_tela_menu(uint8_t opcao) {
    Display_FillScreen(COLOR_BLACK);
    Display_FillRect(0U, 0U, 240U, 6U, COLOR_BLUE);
    Display_FillRect(0U, 234U, 240U, 6U, COLOR_BLUE);
    Display_FillRect(0U, 0U, 6U, 240U, COLOR_BLUE);
    Display_FillRect(234U, 0U, 6U, 240U, COLOR_BLUE);

    Fonte_DesenharTexto(36U, 28U, "PAC-MAN", COLOR_YELLOW, COLOR_BLACK, 4U);

    desenhar_pacman_sprite(76, 92, DIR_DIREITA, 1U, 0U);
    Display_FillRect(94U, 90U, 4U, 4U, COLOR_WHITE);
    Display_FillRect(108U, 90U, 4U, 4U, COLOR_WHITE);
    desenhar_fantasma_sprite(134, 92, COLOR_RED, 0U, 0U);
    desenhar_fantasma_sprite(154, 92, COLOR_CYAN, 0U, 0U);
    desenhar_fantasma_sprite(174, 92, COLOR_MAGENTA, 0U, 0U);

    Fonte_DesenharTexto(60U, 128U, (opcao == 0U) ? "> NIVEL 1" : "  NIVEL 1",
                        (opcao == 0U) ? COLOR_YELLOW : COLOR_WHITE, COLOR_BLACK, 2U);
    Fonte_DesenharTexto(60U, 154U, (opcao == 1U) ? "> NIVEL 2" : "  NIVEL 2",
                        (opcao == 1U) ? COLOR_YELLOW : COLOR_WHITE, COLOR_BLACK, 2U);

    Fonte_DesenharTexto(36U, 196U, "BTN A: INICIAR", COLOR_GREEN, COLOR_BLACK, 1U);
    Fonte_DesenharTexto(36U, 212U, "BTN B: TROCAR NIVEL", COLOR_CYAN, COLOR_BLACK, 1U);
}

static void desenhar_tela_pausa(void) {
    Display_FillRect(30U, 72U, 180U, 96U, COLOR_NAVY);
    Display_FillRect(30U, 72U, 180U, 4U, COLOR_YELLOW);
    Display_FillRect(30U, 164U, 180U, 4U, COLOR_YELLOW);
    Display_FillRect(30U, 72U, 4U, 96U, COLOR_YELLOW);
    Display_FillRect(206U, 72U, 4U, 96U, COLOR_YELLOW);

    Fonte_DesenharTexto(66U, 88U, "PAUSADO", COLOR_YELLOW, COLOR_NAVY, 2U);
    Fonte_DesenharTexto(46U, 122U, "BTN A: CONTINUAR", COLOR_GREEN, COLOR_NAVY, 1U);
    Fonte_DesenharTexto(46U, 140U, "BTN B: MENU", COLOR_CYAN, COLOR_NAVY, 1U);
}

static void desenhar_tela_transicao(uint32_t pontos) {
    Display_FillScreen(COLOR_BLACK);
    Fonte_DesenharTexto(48U, 70U, "NIVEL 1", COLOR_GREEN, COLOR_BLACK, 3U);
    Fonte_DesenharTexto(36U, 106U, "COMPLETO!", COLOR_YELLOW, COLOR_BLACK, 3U);
    Fonte_DesenharTexto(48U, 152U, "PONTOS:", COLOR_WHITE, COLOR_BLACK, 2U);
    Fonte_DesenharNumero(138U, 152U, pontos, 4U, COLOR_CYAN, COLOR_BLACK, 2U);
    Fonte_DesenharTexto(36U, 194U, "INDO PARA NIVEL 2...", COLOR_WHITE, COLOR_BLACK, 1U);
}

static void desenhar_tela_fim(uint8_t vitoria, uint32_t pontos) {
    Display_FillScreen(COLOR_BLACK);
    if (vitoria) {
        Fonte_DesenharTexto(36U, 54U, "VITORIA!", COLOR_GREEN, COLOR_BLACK, 3U);
    } else {
        Fonte_DesenharTexto(24U, 54U, "GAME OVER", COLOR_RED, COLOR_BLACK, 3U);
    }

    Fonte_DesenharTexto(42U, 114U, "PONTOS:", COLOR_WHITE, COLOR_BLACK, 2U);
    Fonte_DesenharNumero(132U, 114U, pontos, 4U, COLOR_YELLOW, COLOR_BLACK, 2U);

    Fonte_DesenharTexto(36U, 174U, "BTN A: JOGAR DE NOVO", COLOR_GREEN, COLOR_BLACK, 1U);
    Fonte_DesenharTexto(36U, 194U, "BTN B: VOLTAR MENU", COLOR_CYAN, COLOR_BLACK, 1U);
}

static void vAcelerometroTask(void *arg) {
    (void)arg;
    AcelerometroData_t sample;
    sample.ax = 0;
    sample.ay = 0;
    sample.az = 0;
    sample.tilt_x = 0.0f;
    sample.tilt_y = 0.0f;
    sample.ok = 0U;

    uint8_t ready = Acelerometro_Init();
    if (ready) {
        Acelerometro_Calibrate();
        sample.ok = 1U;
    }
    xQueueOverwrite(qAcel, &sample);

    TickType_t last = xTaskGetTickCount();
    for (;;) {
        if (ready) {
            if (gRecalibrarAcel != 0U) {
                gRecalibrarAcel = 0U;
                Acelerometro_Calibrate();
                last = xTaskGetTickCount();
            }
            Acelerometro_Read(&sample);
        } else {
            sample.ok = 0U;
        }
        xQueueOverwrite(qAcel, &sample);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(10));
    }
}

static void vPacManTask(void *arg) {
    (void)arg;
    AcelerometroData_t acel;
    acel.tilt_x = 0.0f;
    acel.tilt_y = 0.0f;
    acel.ok = 0U;

    uint8_t anim_cont = 0U;
    TickType_t last = xTaskGetTickCount();

    for (;;) {
        xQueuePeek(qAcel, &acel, 0);

        if (xSemaphoreTake(xMutexJogo, portMAX_DELAY) == pdTRUE) {
            if (gJogo.estado == ESTADO_JOGO) {
                PacMan_t *p = &gJogo.pacman;
                float dt = 0.02f;

                float ax = acel.tilt_x * 420.0f;
                float ay = acel.tilt_y * 420.0f;

                p->vx = clamp_f(p->vx * 0.88f + ax * dt, -95.0f, 95.0f);
                p->vy = clamp_f(p->vy * 0.88f + ay * dt, -95.0f, 95.0f);

                if (abs_f(p->vx) < 2.0f && acel.tilt_x == 0.0f) p->vx = 0.0f;
                if (abs_f(p->vy) < 2.0f && acel.tilt_y == 0.0f) p->vy = 0.0f;

                int16_t col_atual = px_para_col(p->x);
                int16_t lin_atual = px_para_lin(p->y);

                float nx = p->x + p->vx * dt;
                if (!colide_parede(gJogo.mapa, nx, p->y, PACMAN_COL_RAIO)) {
                    p->x = nx;
                } else {
                    int16_t dir_c = (p->vx > 0.0f) ? 1 : -1;
                    if (abs_f(p->vx) > 5.0f && !Mapas_EhParede(gJogo.mapa, (int16_t)(col_atual + dir_c), lin_atual)) {
                        float cy = centro_tile_y((uint8_t)lin_atual);
                        float dy = cy - p->y;
                        float ajuste = clamp_f(dy, -1.6f, 1.6f);
                        if (!colide_parede(gJogo.mapa, p->x, p->y + ajuste, PACMAN_COL_RAIO)) {
                            p->y += ajuste;
                        }
                    } else {
                        p->vx = 0.0f;
                    }
                }

                col_atual = px_para_col(p->x);
                lin_atual = px_para_lin(p->y);

                float ny = p->y + p->vy * dt;
                if (!colide_parede(gJogo.mapa, p->x, ny, PACMAN_COL_RAIO)) {
                    p->y = ny;
                } else {
                    int16_t dir_l = (p->vy > 0.0f) ? 1 : -1;
                    if (abs_f(p->vy) > 5.0f && !Mapas_EhParede(gJogo.mapa, col_atual, (int16_t)(lin_atual + dir_l))) {
                        float cx = centro_tile_x((uint8_t)col_atual);
                        float dx = cx - p->x;
                        float ajuste = clamp_f(dx, -1.6f, 1.6f);
                        if (!colide_parede(gJogo.mapa, p->x + ajuste, p->y, PACMAN_COL_RAIO)) {
                            p->x += ajuste;
                        }
                    } else {
                        p->vy = 0.0f;
                    }
                }

                if (abs_f(p->vx) > abs_f(p->vy)) {
                    if (p->vx > 3.0f)       p->dir = DIR_DIREITA;
                    else if (p->vx < -3.0f) p->dir = DIR_ESQUERDA;
                } else {
                    if (p->vy > 3.0f)       p->dir = DIR_BAIXO;
                    else if (p->vy < -3.0f) p->dir = DIR_CIMA;
                }

                anim_cont++;
                if (anim_cont >= 7U) {
                    anim_cont = 0U;
                    p->boca_aberta = !p->boca_aberta;
                }

                int16_t col = px_para_col(p->x);
                int16_t lin = px_para_lin(p->y);
                if (col >= 0 && col < (int16_t)MAPA_COLS && lin >= 0 && lin < (int16_t)MAPA_LINHAS) {
                    uint8_t tile = gJogo.mapa[lin][col];
                    if (tile == TILE_PASTILHA) {
                        gJogo.mapa[lin][col] = TILE_VAZIO;
                        gJogo.pontuacao += 10U;
                        if (gJogo.pastilhas_restantes > 0U) {
                            gJogo.pastilhas_restantes--;
                        }
                    } else if (tile == TILE_SUPER) {
                        gJogo.mapa[lin][col] = TILE_VAZIO;
                        gJogo.pontuacao += 50U;
                        gJogo.power_ms = POWER_DURACAO_MS;
                        if (gJogo.pastilhas_restantes > 0U) {
                            gJogo.pastilhas_restantes--;
                        }
                    }
                }
            }
            xSemaphoreGive(xMutexJogo);
        }

        vTaskDelayUntil(&last, pdMS_TO_TICKS(20));
    }
}

static uint32_t prox_rand(uint32_t *seed) {
    *seed = (*seed * 1103515245U) + 12345U;
    return (*seed >> 16) & 0x7FFFU;
}

static void escolher_direcao_fantasma(const JogoEstado_t *j, uint8_t id, uint32_t *seed) {
    static const int8_t dx[4] = {1, -1, 0, 0};
    static const int8_t dy[4] = {0, 0, -1, 1};

    const Fantasma_t *f = &j->fantasmas[id];
    int16_t col = px_para_col(f->x);
    int16_t lin = px_para_lin(f->y);

    int16_t alvo_c = px_para_col(j->pacman.x);
    int16_t alvo_l = px_para_lin(j->pacman.y);

    if (id == 2U && j->power_ms == 0U) {
        if (j->pacman.dir == DIR_DIREITA)       alvo_c += 2;
        else if (j->pacman.dir == DIR_ESQUERDA) alvo_c -= 2;
        else if (j->pacman.dir == DIR_CIMA)     alvo_l -= 2;
        else                                    alvo_l += 2;
    }

    uint8_t validos[4];
    uint8_t n_validos = 0U;

    for (uint8_t i = 0U; i < 4U; i++) {
        if (dx[i] == -f->dir_x && dy[i] == -f->dir_y) {
            continue;
        }
        if (!Mapas_EhParede(j->mapa, (int16_t)(col + dx[i]), (int16_t)(lin + dy[i]))) {
            validos[n_validos++] = i;
        }
    }

    if (n_validos == 0U) {
        for (uint8_t i = 0U; i < 4U; i++) {
            if (!Mapas_EhParede(j->mapa, (int16_t)(col + dx[i]), (int16_t)(lin + dy[i]))) {
                validos[n_validos++] = i;
            }
        }
    }

    if (n_validos == 0U) {
        return;
    }

    uint8_t escolhida = validos[0];

    if (j->power_ms > 0U) {
        int32_t melhor = -1;
        for (uint8_t k = 0U; k < n_validos; k++) {
            uint8_t d = validos[k];
            int32_t dc = (col + dx[d]) - alvo_c;
            int32_t dl = (lin + dy[d]) - alvo_l;
            if (dc < 0) dc = -dc;
            if (dl < 0) dl = -dl;
            int32_t dist = dc + dl;
            if (dist > melhor) {
                melhor = dist;
                escolhida = d;
            }
        }
    } else if (id == 1U) {
        escolhida = validos[prox_rand(seed) % n_validos];
    } else {
        int32_t melhor = 10000;
        for (uint8_t k = 0U; k < n_validos; k++) {
            uint8_t d = validos[k];
            int32_t dc = (col + dx[d]) - alvo_c;
            int32_t dl = (lin + dy[d]) - alvo_l;
            if (dc < 0) dc = -dc;
            if (dl < 0) dl = -dl;
            int32_t dist = dc + dl;
            if (dist < melhor) {
                melhor = dist;
                escolhida = d;
            }
        }
    }

    gJogo.fantasmas[id].dir_x = dx[escolhida];
    gJogo.fantasmas[id].dir_y = dy[escolhida];
}

static void vFantasmaTask(void *arg) {
    uint8_t id = (uint8_t)(uintptr_t)arg;
    uint32_t seed = 1337U + (uint32_t)id * 7919U;
    int16_t ult_col = -1;
    int16_t ult_lin = -1;
    float ult_x = 0.0f;
    float ult_y = 0.0f;
    TickType_t last = xTaskGetTickCount();

    for (;;) {
        if (xSemaphoreTake(xMutexJogo, portMAX_DELAY) == pdTRUE) {
            if (gJogo.estado == ESTADO_JOGO && gJogo.fantasmas[id].ativo) {
                Fantasma_t *f = &gJogo.fantasmas[id];
                if (abs_f(f->x - ult_x) > 8.0f || abs_f(f->y - ult_y) > 8.0f) {
                    ult_col = -1;
                    ult_lin = -1;
                }

                float vel = (gJogo.nivel >= 2U) ? 46.0f : 34.0f;
                if (id == 0U) vel += 5.0f;
                if (gJogo.power_ms > 0U) vel *= 0.65f;

                float passo = vel * 0.03f;
                int16_t col = px_para_col(f->x);
                int16_t lin = px_para_lin(f->y);
                float cx = centro_tile_x((uint8_t)col);
                float cy = centro_tile_y((uint8_t)lin);

                if ((col != ult_col || lin != ult_lin) &&
                    abs_f(f->x - cx) <= passo &&
                    abs_f(f->y - cy) <= passo) {
                    f->x = cx;
                    f->y = cy;
                    ult_col = col;
                    ult_lin = lin;
                    escolher_direcao_fantasma(&gJogo, id, &seed);
                }

                float nx = f->x + (float)f->dir_x * passo;
                float ny = f->y + (float)f->dir_y * passo;

                if (!colide_parede(gJogo.mapa, nx, ny, FANTASMA_COL_RAIO)) {
                    f->x = nx;
                    f->y = ny;
                } else {
                    f->x = cx;
                    f->y = cy;
                    ult_col = col;
                    ult_lin = lin;
                    escolher_direcao_fantasma(&gJogo, id, &seed);
                }

                ult_x = f->x;
                ult_y = f->y;
            } else {
                ult_col = -1;
                ult_lin = -1;
            }
            xSemaphoreGive(xMutexJogo);
        }

        vTaskDelayUntil(&last, pdMS_TO_TICKS(30));
    }
}

static void vJogoFsmTask(void *arg) {
    (void)arg;
    uint8_t divisor_render = 0U;
    TickType_t last = xTaskGetTickCount();

    for (;;) {
        BotaoEvento_t ev = BOTAO_NENHUM;
        uint8_t tem_ev = (xQueueReceive(qBotoes, &ev, 0) == pdTRUE) ? 1U : 0U;

        if (xSemaphoreTake(xMutexJogo, portMAX_DELAY) == pdTRUE) {
            switch (gJogo.estado) {
                case ESTADO_MENU:
                    if (tem_ev) {
                        if (ev == BOTAO_B) {
                            gJogo.opcao_menu = (gJogo.opcao_menu == 0U) ? 1U : 0U;
                            gJogo.redesenhar_tudo = 1U;
                        } else if (ev == BOTAO_A) {
                            gRecalibrarAcel = 1U;
                            preparar_nivel(&gJogo, (uint8_t)(gJogo.opcao_menu + 1U), 1U);
                            gJogo.estado = ESTADO_JOGO;
                        }
                    }
                    break;

                case ESTADO_JOGO:
                    if (tem_ev && ev == BOTAO_A) {
                        gJogo.estado = ESTADO_PAUSA;
                        gJogo.redesenhar_tudo = 1U;
                        break;
                    }
                    if (tem_ev && ev == BOTAO_B) {
                        gRecalibrarAcel = 1U;
                    }

                    if (gJogo.power_ms > 0U) {
                        gJogo.power_ms = (gJogo.power_ms > 20U) ? (uint16_t)(gJogo.power_ms - 20U) : 0U;
                    }
                    if (gJogo.invuln_ms > 0U) {
                        gJogo.invuln_ms = (gJogo.invuln_ms > 20U) ? (uint16_t)(gJogo.invuln_ms - 20U) : 0U;
                    }

                    gJogo.acumulador_ms = (uint16_t)(gJogo.acumulador_ms + 20U);
                    if (gJogo.acumulador_ms >= 1000U) {
                        gJogo.acumulador_ms = 0U;
                        if (gJogo.tempo_restante_s > 0U) {
                            gJogo.tempo_restante_s--;
                        }
                        if (gJogo.tempo_restante_s == 0U) {
                            gJogo.estado = ESTADO_DERROTA;
                            gJogo.redesenhar_tudo = 1U;
                            break;
                        }
                    }

                    if (gJogo.pastilhas_restantes == 0U) {
                        if (gJogo.nivel < NUM_NIVEIS) {
                            gJogo.estado = ESTADO_PROXIMO_NIVEL;
                            gJogo.transicao_ms = TRANSICAO_MS;
                            gJogo.redesenhar_tudo = 1U;
                        } else {
                            gJogo.estado = ESTADO_VITORIA;
                            gJogo.redesenhar_tudo = 1U;
                        }
                        break;
                    }

                    for (uint8_t i = 0U; i < MAX_FANTASMAS; i++) {
                        if (!gJogo.fantasmas[i].ativo) continue;
                        float dx = gJogo.pacman.x - gJogo.fantasmas[i].x;
                        float dy = gJogo.pacman.y - gJogo.fantasmas[i].y;
                        if ((dx * dx + dy * dy) < 100.0f) {
                            if (gJogo.power_ms > 0U) {
                                gJogo.pontuacao += 200U;
                                gJogo.fantasmas[i].x = centro_tile_x(7U);
                                gJogo.fantasmas[i].y = centro_tile_y(6U);
                                gJogo.fantasmas[i].dir_x = 0;
                                gJogo.fantasmas[i].dir_y = -1;
                            } else if (gJogo.invuln_ms == 0U) {
                                if (gJogo.vidas > 0U) {
                                    gJogo.vidas--;
                                }
                                if (gJogo.vidas == 0U) {
                                    gJogo.estado = ESTADO_DERROTA;
                                    gJogo.redesenhar_tudo = 1U;
                                } else {
                                    reposicionar_entidades(&gJogo);
                                    gJogo.invuln_ms = INVULN_DURACAO_MS;
                                    gJogo.redesenhar_tudo = 1U;
                                }
                                break;
                            }
                        }
                    }
                    break;

                case ESTADO_PAUSA:
                    if (tem_ev) {
                        if (ev == BOTAO_A) {
                            gJogo.estado = ESTADO_JOGO;
                            gJogo.redesenhar_tudo = 1U;
                        } else if (ev == BOTAO_B) {
                            gJogo.estado = ESTADO_MENU;
                            gJogo.redesenhar_tudo = 1U;
                        }
                    }
                    break;

                case ESTADO_PROXIMO_NIVEL:
                    if (gJogo.transicao_ms > 20U) {
                        gJogo.transicao_ms = (uint16_t)(gJogo.transicao_ms - 20U);
                    } else {
                        preparar_nivel(&gJogo, (uint8_t)(gJogo.nivel + 1U), 0U);
                        gJogo.estado = ESTADO_JOGO;
                    }
                    break;

                case ESTADO_VITORIA:
                case ESTADO_DERROTA:
                    if (tem_ev) {
                        if (ev == BOTAO_A) {
                            gRecalibrarAcel = 1U;
                            preparar_nivel(&gJogo, 1U, 1U);
                            gJogo.estado = ESTADO_JOGO;
                        } else if (ev == BOTAO_B) {
                            gJogo.estado = ESTADO_MENU;
                            gJogo.redesenhar_tudo = 1U;
                        }
                    }
                    break;
            }
            xSemaphoreGive(xMutexJogo);
        }

        divisor_render++;
        if (divisor_render >= 2U) {
            divisor_render = 0U;
            xSemaphoreGive(xSemRender);
        }

        vTaskDelayUntil(&last, pdMS_TO_TICKS(20));
    }
}

static void vDisplayTask(void *arg) {
    (void)arg;
    Display_Init();

    int16_t ant_pac_x = 120;
    int16_t ant_pac_y = 120;
    int16_t ant_fan_x[MAX_FANTASMAS] = {120, 120, 120};
    int16_t ant_fan_y[MAX_FANTASMAS] = {120, 120, 120};
    uint8_t ant_fan_ativo[MAX_FANTASMAS] = {0U, 0U, 0U};

    uint32_t ant_pontos = 0xFFFFFFFFU;
    uint16_t ant_tempo = 0xFFFFU;
    uint8_t ant_vidas = 0xFFU;
    uint8_t ant_nivel = 0xFFU;
    uint8_t frame_cont = 0U;

    for (;;) {
        xSemaphoreTake(xSemRender, portMAX_DELAY);

        uint8_t redesenhar = 0U;
        if (xSemaphoreTake(xMutexJogo, portMAX_DELAY) == pdTRUE) {
            gSnapshot = gJogo;
            redesenhar = gJogo.redesenhar_tudo;
            gJogo.redesenhar_tudo = 0U;
            xSemaphoreGive(xMutexJogo);
        }

        frame_cont++;

        if (gSnapshot.estado == ESTADO_MENU) {
            if (redesenhar) {
                desenhar_tela_menu(gSnapshot.opcao_menu);
            }
        } else if (gSnapshot.estado == ESTADO_PAUSA) {
            if (redesenhar) {
                desenhar_tela_pausa();
            }
        } else if (gSnapshot.estado == ESTADO_PROXIMO_NIVEL) {
            if (redesenhar) {
                desenhar_tela_transicao(gSnapshot.pontuacao);
            }
        } else if (gSnapshot.estado == ESTADO_VITORIA) {
            if (redesenhar) {
                desenhar_tela_fim(1U, gSnapshot.pontuacao);
            }
        } else if (gSnapshot.estado == ESTADO_DERROTA) {
            if (redesenhar) {
                desenhar_tela_fim(0U, gSnapshot.pontuacao);
            }
        } else if (gSnapshot.estado == ESTADO_JOGO) {
            if (redesenhar) {
                Display_FillScreen(COLOR_BLACK);
                desenhar_hud(&gSnapshot, 1U);
                for (uint8_t l = 0U; l < MAPA_LINHAS; l++) {
                    for (uint8_t c = 0U; c < MAPA_COLS; c++) {
                        desenhar_tile(gSnapshot.mapa, c, l);
                    }
                }
                ant_pontos = gSnapshot.pontuacao;
                ant_tempo  = gSnapshot.tempo_restante_s;
                ant_vidas  = gSnapshot.vidas;
                ant_nivel  = gSnapshot.nivel;
            } else {
                restaurar_area_tiles(gSnapshot.mapa, ant_pac_x, ant_pac_y, PACMAN_RAIO);
                for (uint8_t i = 0U; i < MAX_FANTASMAS; i++) {
                    if (ant_fan_ativo[i]) {
                        restaurar_area_tiles(gSnapshot.mapa, ant_fan_x[i], ant_fan_y[i], FANTASMA_RAIO);
                    }
                }

                if (ant_pontos != gSnapshot.pontuacao ||
                    ant_tempo  != gSnapshot.tempo_restante_s ||
                    ant_vidas  != gSnapshot.vidas ||
                    ant_nivel  != gSnapshot.nivel) {
                    desenhar_hud(&gSnapshot, 0U);
                    ant_pontos = gSnapshot.pontuacao;
                    ant_tempo  = gSnapshot.tempo_restante_s;
                    ant_vidas  = gSnapshot.vidas;
                    ant_nivel  = gSnapshot.nivel;
                }
            }

            uint8_t assustado = (gSnapshot.power_ms > 0U) ? 1U : 0U;
            uint8_t alerta = (gSnapshot.power_ms > 0U && gSnapshot.power_ms < 2000U && ((frame_cont & 2U) != 0U)) ? 1U : 0U;

            for (uint8_t i = 0U; i < MAX_FANTASMAS; i++) {
                ant_fan_ativo[i] = gSnapshot.fantasmas[i].ativo;
                if (gSnapshot.fantasmas[i].ativo) {
                    int16_t fx = (int16_t)gSnapshot.fantasmas[i].x;
                    int16_t fy = (int16_t)gSnapshot.fantasmas[i].y;
                    desenhar_fantasma_sprite(fx, fy, gSnapshot.fantasmas[i].cor, assustado, alerta);
                    ant_fan_x[i] = fx;
                    ant_fan_y[i] = fy;
                }
            }

            int16_t px = (int16_t)gSnapshot.pacman.x;
            int16_t py = (int16_t)gSnapshot.pacman.y;
            uint8_t piscando = (gSnapshot.invuln_ms > 0U && ((frame_cont & 2U) != 0U)) ? 1U : 0U;
            desenhar_pacman_sprite(px, py, gSnapshot.pacman.dir, gSnapshot.pacman.boca_aberta, piscando);
            ant_pac_x = px;
            ant_pac_y = py;
        }
    }
}

void Jogo_Init(void) {
    gJogo.estado = ESTADO_MENU;
    gJogo.nivel = 1U;
    gJogo.opcao_menu = 0U;
    gJogo.vidas = VIDAS_INICIAIS;
    gJogo.pontuacao = 0U;
    gJogo.redesenhar_tudo = 1U;

    xMutexJogo = xSemaphoreCreateMutex();
    xSemRender = xSemaphoreCreateBinary();
    qAcel      = xQueueCreate(1, sizeof(AcelerometroData_t));
    qBotoes    = xQueueCreate(8, sizeof(BotaoEvento_t));

    Botoes_Init(qBotoes);

    xTaskCreate(vAcelerometroTask, "ACEL",   256, NULL,          4, NULL);
    xTaskCreate(vJogoFsmTask,      "FSM",    256, NULL,          3, NULL);
    xTaskCreate(vPacManTask,       "PACMAN", 256, NULL,          3, NULL);
    xTaskCreate(vFantasmaTask,     "GHOST0", 192, (void *)0U,    2, NULL);
    xTaskCreate(vFantasmaTask,     "GHOST1", 192, (void *)1U,    2, NULL);
    xTaskCreate(vFantasmaTask,     "GHOST2", 192, (void *)2U,    2, NULL);
    xTaskCreate(vDisplayTask,      "DISP",   256, NULL,          1, NULL);

    xSemaphoreGive(xSemRender);
}
