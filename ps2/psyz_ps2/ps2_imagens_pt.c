// SPDX-License-Identifier: MIT
// Imagens com texto em português (docs/TRADUCAO.md, "Imagens"). A tabela
// imagens_pt.h é gerada no build (ferramentas/traducao/imagens.py, a partir do
// disco do usuário) só com TRADUCAO=1; sem ela, nada muda. Depois de cada
// LoadImage, os retângulos tocados pela carga são conferidos pela soma do
// original: só troca se a imagem que chegou for exatamente a esperada.
#include "ps2_imagens_pt.h"
#include <stddef.h>
#include <stdio.h>

typedef struct {
    uint16_t x, y, w, h;  // na VRAM, em pontos de 16 bits
    uint32_t somaOrig;    // FNV-1a dos pontos originais
    uint32_t somaNova;    // idem, dos trocados (já aplicado: nada a fazer)
    const uint16_t* dados;
} Ps2ImagemPt;

#ifdef SOTN_TRADUCAO
#include "imagens_pt.h" // falta = erro (ps2_compilar.sh gera com TRADUCAO=1)
#else
static const Ps2ImagemPt g_imagensPt[1];
#define IMAGENS_PT_N 0
#endif

static uint32_t Soma(const uint16_t* vram, const Ps2ImagemPt* im) {
    uint32_t h = 0x811C9DC5u;
    for (int j = 0; j < im->h; j++) {
        const uint16_t* p = vram + (im->y + j) * 1024 + im->x;
        for (int i = 0; i < im->w; i++) {
            h = (h ^ (p[i] & 0xFF)) * 0x01000193u;
            h = (h ^ (p[i] >> 8)) * 0x01000193u;
        }
    }
    return h;
}

int Ps2ImagensPt_Aplicar(uint16_t* vram, int x, int y, int w, int h, int* sx,
                         int* sy, int* sw, int* sh) {
    int n = 0, x0 = 1024, y0 = 512, x1 = 0, y1 = 0;
    if (!vram || w <= 0 || h <= 0) {
        return 0;
    }
    for (int k = 0; k < IMAGENS_PT_N; k++) {
        const Ps2ImagemPt* im = &g_imagensPt[k];
        if (im->x >= x + w || im->x + im->w <= x || im->y >= y + h ||
            im->y + im->h <= y) {
            continue; // a carga não tocou neste retângulo
        }
        uint32_t s = Soma(vram, im);
        if (s != im->somaOrig) {
#ifdef PS2_LOG
            if (s != im->somaNova) {
                printf("imagens pt: %d (%d,%d) carga %d,%d %dx%d soma %08x\n", k, im->x,
                       im->y, x, y, w, h, (unsigned)s);
            }
#endif
            continue; // não é (ou ainda não é inteira) a imagem esperada
        }
        for (int j = 0; j < im->h; j++) {
            uint16_t* p = vram + (im->y + j) * 1024 + im->x;
            for (int i = 0; i < im->w; i++) {
                p[i] = im->dados[j * im->w + i];
            }
        }
        n++;
        x0 = im->x < x0 ? im->x : x0;
        y0 = im->y < y0 ? im->y : y0;
        x1 = im->x + im->w > x1 ? im->x + im->w : x1;
        y1 = im->y + im->h > y1 ? im->y + im->h : y1;
    }
    if (n) {
        *sx = x0, *sy = y0, *sw = x1 - x0, *sh = y1 - y0;
    }
    return n;
}

int Ps2ImagensPt_Total(void) { return IMAGENS_PT_N; }
