// SPDX-License-Identifier: MIT
// O tema das telas lido do disco do jogador (tema_sotn.h). Sem nada do PS2: também compila no PC
// (ps2/testes/telas_sotn_pc.c), para ver as telas.
#include "tema_sotn.h"
#include "ps2_fonte_pt.h"
#include <string.h>

enum { BLOCO = 0x2000, BLOCO_W = 32, BLOCO_H = 128 };

// Onde o jogo põe cada bloco de 8 KB (D_800AC958 no decomp): x da VRAM; o y sobe 128 quando (i & 2).
static const uint16_t kBlocoX[32] = {
    0x200, 0x220, 0x200, 0x220, 0x240, 0x260, 0x240, 0x260, 0x280, 0x2A0, 0x280, 0x2A0, 0x2C0, 0x2E0, 0x2C0, 0x2E0,
    0x300, 0x320, 0x300, 0x320, 0x340, 0x360, 0x340, 0x360, 0x380, 0x3A0, 0x380, 0x3A0, 0x3C0, 0x3E0, 0x3C0, 0x3E0,
};

static uint16_t bloco[BLOCO_H][BLOCO_W]; // um bloco por vez: nada de 256 KB na RAM

static int le_bloco(TemaSotnLer ler, void* ctx, const char* nome, int i) {
    return ler(ctx, nome, (long)i * BLOCO, bloco, BLOCO) == BLOCO;
}

static uint32_t rgb(uint16_t c) {
    return (uint32_t)((c & 31) << 3) << 16 | (uint32_t)((c >> 5 & 31) << 3) << 8 | (uint32_t)((c >> 10 & 31) << 3);
}

int tema_sotn_le(TemaSotn* t, TemaSotnLer ler, void* ctx) {
    static const char kTitulo[] = "BIN/F_TITLE0.BIN";
    static uint16_t logo_pal[256];
    memset(t, 0, sizeof(*t));
    // 1) a pedra e as duas paletas: os blocos 0..15 (x 0..255 em palavras = 0..511 em pontos de 8 bits)
    for (int i = 0; i < 16; i++) {
        if (!le_bloco(ler, ctx, kTitulo, i)) return 0;
        int bx = kBlocoX[i] - 0x200, by = (i & 2) ? BLOCO_H : 0;
        for (int r = 0; r < BLOCO_H; r++) {
            int y = by + r;
            for (int h = 0; h < BLOCO_W; h++) {
                uint16_t w = bloco[r][h];
                int x = (bx + h) * 2;
                if (y < TEMA_FUNDO_H) {
                    for (int k = 0; k < 2; k++) {
                        int fx = x + k - TEMA_FUNDO_X0;
                        if (fx >= 0 && fx < TEMA_FUNDO_W) t->fundo[y][fx] = (uint8_t)(k ? w >> 8 : w & 0xFF);
                    }
                } else if (y == 240) {
                    logo_pal[bx + h] = w;
                } else if (y == 241) {
                    t->fundo_pal[bx + h] = w;
                }
            }
        }
    }
    // 2) o logo, na metade: os blocos 16..31 de cima (y 0..127), cada ponto a média de 2 x 2 (sem o índice 0)
    for (int i = 16; i < 32; i++) {
        if (i & 2) continue;
        if (!le_bloco(ler, ctx, kTitulo, i)) return 0;
        int bx = (kBlocoX[i] - 0x300) * 2; // em pontos, a partir do começo do logo
        for (int oy = 0; oy < TEMA_LOGO_H; oy++)
            for (int ox = 0; ox < BLOCO_W; ox++) {
                unsigned r = 0, g = 0, b = 0, n = 0;
                for (int dy = 0; dy < 2; dy++)
                    for (int dx = 0; dx < 2; dx++) {
                        uint16_t w = bloco[oy * 2 + dy][ox];
                        uint8_t idx = (uint8_t)(dx ? w >> 8 : w & 0xFF);
                        if (!idx) continue;
                        uint32_t c = rgb(logo_pal[idx]);
                        r += c >> 16, g += (c >> 8) & 255, b += c & 255, n++;
                    }
                if (n) t->logo[oy][bx / 2 + ox] = (n * 64u - 1u) << 24 | (r / n) << 16 | (g / n) << 8 | (b / n);
            }
    }
    // 3) a fonte 8x8: F_GAME.BIN, bloco 24, e os acentos por cima (o 'A' confere que é a fonte certa)
    if (ler(ctx, "BIN/F_GAME.BIN", 24L * BLOCO, t->fonte, BLOCO) != BLOCO) return 0;
    if (!Ps2FontePt_AplicarBloco(&t->fonte[0][0])) return 0;
    // a paleta da pedra tem de ter cor (o arquivo certo, não um bloco zerado)
    int cores = 0;
    for (int i = 1; i < 256; i++) cores += t->fundo_pal[i] != 0;
    return cores > 200;
}
