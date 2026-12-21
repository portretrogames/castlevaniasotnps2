// SPDX-License-Identifier: MIT
// Letras acentuadas do português na fonte 8x8 do SOTN (tradução PT-BR,
// docs/TRADUCAO.md).
//
// A fonte 8x8 (menus, nomes, diálogos das cenas) vem do BIN/F_GAME.BIN e fica
// na VRAM em x 896..927, y 256..383: 16 x 16 células de 8x8, 4 bits por ponto
// (índice 6 = letra). A célula c é desenhada pelo menu como o byte c
// (MenuDrawChar, sotn_str converte o texto) e pelas cenas como o byte c+0x20
// (st0/cutscene.c). A versão americana só tem ASCII; as células 0x60..0xDF são
// kana/kanji do japonês, que o texto americano não usa. Quando o jogo carrega
// esse bloco (LoadImage do retângulo 896,256 32x128), trocamos as células
// 0xB1..0xCB pelas letras abaixo — desenhadas aqui, no estilo da fonte (nada
// do disco vem para o código). A mesma tabela está no sotn_str (patch do
// decomp) e no conversor ps2/ferramentas/traducao/.
#include <stdint.h>
#include "ps2_fonte_pt.h"

#define FONTE_X 896
#define FONTE_Y 256
#define TINTA 6

typedef struct {
    unsigned char celula;
    const char* linhas[8];
} Letra;

// Minúsculas: corpo nas linhas 2..6 (como a fonte), acento nas linhas 0..1.
// Maiúsculas: corpo de 5 linhas (2..6) e acento de 2 linhas, como nas minúsculas
// (com o corpo de 7 linhas o acento colava na letra e virava um borrão — teste
// de 05/12 no PCSX2). Ç fica com a altura normal e a cedilha na linha 7.
static const Letra kLetras[] = {
    {0xB1, {"....#...", "...#....", "..###...", ".....#..", "..####..", ".#...#..", "..#####.", "........"}}, // á
    {0xB2, {"..#.....", "...#....", "..###...", ".....#..", "..####..", ".#...#..", "..#####.", "........"}}, // à
    {0xB3, {"...#....", "..#.#...", "..###...", ".....#..", "..####..", ".#...#..", "..#####.", "........"}}, // â
    {0xB4, {"..##.#..", ".#..#...", "..###...", ".....#..", "..####..", ".#...#..", "..#####.", "........"}}, // ã
    {0xB5, {".....#..", "....#...", "..####..", ".#....#.", ".######.", ".#......", "..####..", "........"}}, // é
    {0xB6, {"...##...", "..#..#..", "..####..", ".#....#.", ".######.", ".#......", "..####..", "........"}}, // ê
    {0xB7, {".....#..", "....#...", "...##...", "....#...", "....#...", "....#...", "...###..", "........"}}, // í
    {0xB8, {".....#..", "....#...", "..####..", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // ó
    {0xB9, {"...##...", "..#..#..", "..####..", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // ô
    {0xBA, {"..##.#..", ".#..#...", "..####..", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // õ
    {0xBB, {".....#..", "....#...", ".#....#.", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // ú
    {0xBC, {"........", "........", "..####..", ".#....#.", ".#......", ".#....#.", "..####..", "....#..."}}, // ç
    {0xBD, {"........", "..#..#..", ".#....#.", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // ü
    {0xBE, {"....#...", "...#....", "...##...", "..#..#..", ".######.", ".#....#.", ".#....#.", "........"}}, // Á
    {0xBF, {"..#.....", "...#....", "...##...", "..#..#..", ".######.", ".#....#.", ".#....#.", "........"}}, // À
    {0xC0, {"...##...", "..#..#..", "...##...", "..#..#..", ".######.", ".#....#.", ".#....#.", "........"}}, // Â
    {0xC1, {"..##.#..", ".#..#...", "...##...", "..#..#..", ".######.", ".#....#.", ".#....#.", "........"}}, // Ã
    {0xC2, {"....#...", "...#....", ".######.", ".#......", ".#####..", ".#......", ".######.", "........"}}, // É
    {0xC3, {"...##...", "..#..#..", ".######.", ".#......", ".#####..", ".#......", ".######.", "........"}}, // Ê
    {0xC4, {"....#...", "...#....", "...###..", "....#...", "....#...", "....#...", "...###..", "........"}}, // Í
    {0xC5, {"....#...", "...#....", "..####..", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // Ó
    {0xC6, {"...##...", "..#..#..", "..####..", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // Ô
    {0xC7, {"..##.#..", ".#..#...", "..####..", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // Õ
    {0xC8, {"....#...", "...#....", ".#....#.", ".#....#.", ".#....#.", ".#....#.", "..####..", "........"}}, // Ú
    {0xC9, {"...###..", "..#...#.", ".#......", ".#......", ".#......", "..#...#.", "...###..", "....#..."}}, // Ç
    {0xCA, {"...##...", "..#..#..", "...##...", "........", "..####..", "........", "........", "........"}}, // º
    {0xCB, {"...##...", ".....#..", "...###..", "..#..#..", "...###..", "........", "..####..", "........"}}, // ª
};

// A célula 'A' (0x21) da fonte americana: só troca se o bloco é mesmo a fonte.
static const char* const kConfereA[8] = {
    "...##...", "..#..#..", ".#....#.", ".######.", ".#....#.", ".#....#.", ".#....#.", "........"};

// Onde a fonte está: na VRAM inteira (1024 palavras por linha, em x 896, y 256) ou num bloco solto de
// 32 x 128 palavras (Ps2FontePt_AplicarBloco: a cópia das telas, tema_sotn.c).
static int base_x = FONTE_X, base_y = FONTE_Y, passo = 1024;

static uint16_t* Palavra(uint16_t* vram, int celula, int linha, int ponto) {
    int x = base_x + (celula & 0xF) * 2 + ponto / 4;
    int y = base_y + (celula >> 4) * 8 + linha;
    return &vram[y * passo + x];
}

static int Ponto(uint16_t* vram, int celula, int linha, int ponto) {
    return (*Palavra(vram, celula, linha, ponto) >> ((ponto & 3) * 4)) & 0xF;
}

static void Pintar(uint16_t* vram, int celula, int linha, int ponto, int cor) {
    uint16_t* p = Palavra(vram, celula, linha, ponto);
    int s = (ponto & 3) * 4;
    *p = (uint16_t)((*p & ~(0xF << s)) | (cor << s));
}

int Ps2FontePt_Aplicar(uint16_t* vram) {
    for (int l = 0; l < 8; l++)
        for (int p = 0; p < 8; p++)
            if ((Ponto(vram, 0x21, l, p) != 0) != (kConfereA[l][p] == '#'))
                return 0;
    for (unsigned i = 0; i < sizeof(kLetras) / sizeof(kLetras[0]); i++)
        for (int l = 0; l < 8; l++)
            for (int p = 0; p < 8; p++)
                Pintar(vram, kLetras[i].celula, l, p,
                       kLetras[i].linhas[l][p] == '#' ? TINTA : 0);
    return 1;
}

int Ps2FontePt_AplicarBloco(uint16_t* bloco) {
    base_x = 0, base_y = 0, passo = 32;
    int ok = Ps2FontePt_Aplicar(bloco);
    base_x = FONTE_X, base_y = FONTE_Y, passo = 1024;
    return ok;
}

int Ps2FontePt_EhAFonte(int x, int y, int w, int h) {
    return x == FONTE_X && y == FONTE_Y && w == 32 && h == 128;
}
