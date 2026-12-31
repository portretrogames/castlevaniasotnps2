// SPDX-License-Identifier: MIT
// Imagens com texto em português (docs/TRADUCAO.md, "Imagens"). A tabela
// imagens_pt.h é gerada no build (ferramentas/traducao/imagens.py) só com
// TRADUCAO=1; sem ela, nada muda. Ela não tem ponto nenhum do jogo: cada imagem
// é uma receita ("copie estas letras daqui, desenhe isto ali"), montada aqui
// com o que o jogo acabou de ler do disco do jogador. Depois de cada LoadImage:
//  1. fontes (retângulos de onde se copia) que chegaram inteiras, pela soma:
//     as partes das imagens que saem delas são montadas, uma vez só;
//  2. imagens já montadas cujo original está na VRAM, pela soma: são trocadas.
#include "ps2_imagens_pt.h"
#include <stddef.h>
#include <stdio.h>

typedef struct {
    uint16_t x, y, w, h;  // na VRAM, em pontos de 16 bits
    uint32_t somaOrig;    // FNV-1a dos pontos originais
    uint32_t somaNova;    // idem, dos trocados (já aplicado: nada a fazer)
    const uint16_t* receita;
    uint16_t nReceita;
    uint16_t pos;         // onde a imagem montada fica em g_montadas
    uint32_t fontes;      // bit k: copia de g_fontesPt[k]
} Ps2ImagemPt;

typedef struct {
    uint16_t x, y, w, h;
    uint32_t soma;
} Ps2FonteImg;

#ifdef SOTN_TRADUCAO
#include "imagens_pt.h" // falta = erro (ps2_compilar.sh gera com TRADUCAO=1)
#else
static const Ps2ImagemPt g_imagensPt[1];
static const Ps2FonteImg g_fontesPt[1];
#define IMAGENS_PT_N 0
#define FONTES_PT_N 0
#define IMAGENS_PT_PONTOS 1
#endif

static uint16_t g_montadas[IMAGENS_PT_PONTOS];
static uint32_t g_fontesProntas; // bit k: g_fontesPt[k] já foi copiada
static uint8_t g_desenhada[IMAGENS_PT_N + 1]; // imagem sem fonte, já montada

static uint32_t Soma(const uint16_t* vram, int x, int y, int w, int alt) {
    uint32_t h = 0x811C9DC5u;
    for (int j = 0; j < alt; j++) {
        const uint16_t* p = vram + (y + j) * 1024 + x;
        for (int i = 0; i < w; i++) {
            h = (h ^ (p[i] & 0xFF)) * 0x01000193u;
            h = (h ^ (p[i] >> 8)) * 0x01000193u;
        }
    }
    return h;
}

// Segue a receita e grava na imagem montada o que sai da fonte k (e o que é
// desenhado aqui: repetir a cada fonte dá no mesmo). k = -1: imagem toda
// desenhada, sem fonte. Ordens da receita: imagens.py, OP_*.
static void Montar(const uint16_t* vram, const Ps2ImagemPt* im, int k) {
    const Ps2FonteImg* f = k >= 0 ? &g_fontesPt[k] : NULL;
    const uint16_t* r = im->receita;
    const uint16_t* fim = r + im->nReceita;
    uint16_t* d = g_montadas + im->pos;
    int i = 0; // ponto de 4 bits na imagem
    while (r < fim) {
        int op = *r >> 14, n = *r & 0x3FFF, de = 0, pos = 0, cor = 0;
        const uint16_t* pontos = NULL;
        r++;
        if (op == 1) {
            cor = *r++;
        } else if (op == 2) {
            de = *r++;
            pos = *r++;
            if (de != k) {
                i += n; // de outra fonte
                continue;
            }
        } else if (op == 3) {
            pontos = r;
            r += (n + 3) / 4;
        }
        for (int m = 0; m < n; m++, i++) {
            int s = 4 * (i & 3);
            if (op == 2) {
                int p = pos + m, w4 = f->w * 4;
                int x = p % w4, y = p / w4;
                cor = vram[(f->y + y) * 1024 + f->x + x / 4] >> (4 * (x & 3)) & 15;
            } else if (op == 3) {
                cor = pontos[m / 4] >> (4 * (m & 3)) & 15;
            }
            d[i / 4] = (uint16_t)((d[i / 4] & ~(15 << s)) | cor << s);
        }
    }
}

static int Toca(int ax, int ay, int aw, int ah, int x, int y, int w, int h) {
    return ax < x + w && ax + aw > x && ay < y + h && ay + ah > y;
}

int Ps2ImagensPt_Aplicar(uint16_t* vram, int x, int y, int w, int h, int* sx,
                         int* sy, int* sw, int* sh) {
    int n = 0, x0 = 1024, y0 = 512, x1 = 0, y1 = 0;
    uint32_t novas = 0; // fontes que chegaram nesta carga
    if (!vram || w <= 0 || h <= 0) {
        return 0;
    }
    for (int k = 0; k < FONTES_PT_N; k++) {
        const Ps2FonteImg* f = &g_fontesPt[k];
        if ((g_fontesProntas >> k & 1) || !Toca(f->x, f->y, f->w, f->h, x, y, w, h) ||
            Soma(vram, f->x, f->y, f->w, f->h) != f->soma) {
            continue;
        }
        for (int m = 0; m < IMAGENS_PT_N; m++) {
            if (g_imagensPt[m].fontes >> k & 1) {
                Montar(vram, &g_imagensPt[m], k);
            }
        }
        novas |= 1u << k;
    }
    g_fontesProntas |= novas;
    for (int k = 0; k < IMAGENS_PT_N; k++) {
        const Ps2ImagemPt* im = &g_imagensPt[k];
        if (im->fontes & ~g_fontesProntas) {
            continue; // ainda falta ler uma parte do disco
        }
        // a imagem pode ter chegado antes da fonte dela: confere nas duas horas
        if (!Toca(im->x, im->y, im->w, im->h, x, y, w, h) && !(im->fontes & novas)) {
            continue;
        }
        uint32_t s = Soma(vram, im->x, im->y, im->w, im->h);
        if (s != im->somaOrig) {
#ifdef PS2_LOG
            if (s != im->somaNova) {
                printf("imagens pt: %d (%d,%d) carga %d,%d %dx%d soma %08x\n", k, im->x,
                       im->y, x, y, w, h, (unsigned)s);
            }
#endif
            continue; // não é (ou ainda não é inteira) a imagem esperada
        }
        if (!im->fontes && !g_desenhada[k]) {
            g_desenhada[k] = 1;
            Montar(vram, im, -1);
        }
        for (int j = 0; j < im->h; j++) {
            uint16_t* p = vram + (im->y + j) * 1024 + im->x;
            for (int i = 0; i < im->w; i++) {
                p[i] = g_montadas[im->pos + j * im->w + i];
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
