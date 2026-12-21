// SPDX-License-Identifier: MIT
// O tema das telas antes do jogo (AJUSTES, título, apoio, trapaças), no modelo do port do Yu-Gi-Oh FM e do
// Tekken 3 (kit 0.36.0): tudo lido na hora do disco do jogador, nada do jogo no repositório nem no pacote.
//
// Vem do próprio SOTN (USA), achado em 21/12/2026:
// - BIN/F_TITLE0.BIN (a tela título, 32 blocos de 32 x 128 palavras que o jogo põe na VRAM em
//   x 512..1023, y 0..255; ver LoadStageTileset no decomp): a pedra com o rosto em relevo do fundo
//   (8 bits, 512 x 240, paleta na linha 241) e o logo "Castlevania Symphony of the Night" (8 bits,
//   512 x 123 a partir de x 1024 em pontos, paleta na linha 240);
// - BIN/F_GAME.BIN, bloco 24 (VRAM x 896, y 256): a fonte 8x8 dos menus (4 bits, 16 x 16 células, ASCII
//   a partir do espaço, tinta no índice 6), com os acentos do ps2_fonte_pt.c por cima;
// a moldura das caixas é a própria pedra do fundo, clareada.
#ifndef SOTN_PS2_TEMA_SOTN_H
#define SOTN_PS2_TEMA_SOTN_H
#include <stdint.h>

#define TEMA_FUNDO_W 384 // o meio da pedra (x 64..447): o rosto no centro e folga para correr devagar
#define TEMA_FUNDO_X0 64
#define TEMA_FUNDO_H 240
#define TEMA_LOGO_W 256  // o logo pela metade (512 x 123 -> 256 x 62), na média de 2 x 2
#define TEMA_LOGO_H 62
#define TEMA_FONTE_W 128 // 16 células de 8 pontos, 4 bits: 64 bytes por linha
#define TEMA_FONTE_H 128

typedef struct {
    uint8_t fundo[TEMA_FUNDO_H][TEMA_FUNDO_W];
    uint16_t fundo_pal[256];
    uint32_t logo[TEMA_LOGO_H][TEMA_LOGO_W]; // 0xAARRGGBB já pronto (A = 0: transparente)
    uint16_t fonte[TEMA_FONTE_H][TEMA_FONTE_W / 4]; // o bloco da VRAM como veio (4 pontos por palavra)
} TemaSotn;

// Lê n bytes de 'nome' (ex. "BIN/F_TITLE0.BIN") a partir de 'pos'. Devolve quantos leu.
typedef int (*TemaSotnLer)(void* ctx, const char* nome, long pos, void* dst, int n);

// 1 = tudo lido e conferido (o tamanho dos arquivos, a fonte com o 'A' no lugar).
int tema_sotn_le(TemaSotn* t, TemaSotnLer ler, void* ctx);

#endif
