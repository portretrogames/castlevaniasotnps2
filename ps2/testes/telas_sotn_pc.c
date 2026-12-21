// SPDX-License-Identifier: MIT
// As telas novas do SOTN no PC (ps2/psyz_ps2/ajustes_sotn.c + tema_sotn.c), lidas do disco do jogador:
//   bash ps2/testes/telas_sotn_pc.sh "<Track 1>.bin" /tmp/saida/
// Grava 1_ajustes.ppm .. 6_titulo.ppm. Sem o disco (ou com outro), sai 1.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ajustes_sotn.h"
#include "intro_qr.h"

static FILE* bin;

static int setor(long lba, unsigned char* dst) {
    if (fseek(bin, lba * 2352 + 24, SEEK_SET) != 0) return 0;
    return fread(dst, 1, 2048, bin) == 2048;
}

// Acha "BIN/F_TITLE0.BIN" no ISO 9660: lba e tamanho.
static int acha(const char* nome, long* lba, long* tam) {
    unsigned char s[2048];
    if (!setor(16, s)) return 0;
    long dl = s[156 + 2] | s[156 + 3] << 8 | (long)s[156 + 4] << 16 | (long)s[156 + 5] << 24;
    long dt = s[156 + 10] | s[156 + 11] << 8 | (long)s[156 + 12] << 16 | (long)s[156 + 13] << 24;
    const char* p = nome;
    for (;;) {
        const char* barra = strchr(p, '/');
        size_t n = barra ? (size_t)(barra - p) : strlen(p);
        int achou = 0;
        for (long k = 0; k < (dt + 2047) / 2048 && !achou; k++) {
            if (!setor(dl + k, s)) return 0;
            for (int i = 0; i < 2048 && s[i];) {
                unsigned char* e = s + i;
                int nl = e[32];
                if ((size_t)nl >= n && memcmp(e + 33, p, n) == 0 && (nl == (int)n || e[33 + n] == ';')) {
                    dl = e[2] | e[3] << 8 | (long)e[4] << 16 | (long)e[5] << 24;
                    dt = e[10] | e[11] << 8 | (long)e[12] << 16 | (long)e[13] << 24;
                    achou = 1;
                    break;
                }
                i += e[0];
            }
        }
        if (!achou) return 0;
        if (!barra) break;
        p = barra + 1;
    }
    *lba = dl, *tam = dt;
    return 1;
}

static int ler(void* ctx, const char* nome, long pos, void* dst, int n) {
    (void)ctx;
    long lba, tam;
    unsigned char s[2048];
    if (!acha(nome, &lba, &tam) || pos + n > tam) return 0;
    for (int feito = 0; feito < n;) {
        long abs = pos + feito;
        if (!setor(lba + abs / 2048, s)) return feito;
        int k = 2048 - (int)(abs % 2048);
        if (k > n - feito) k = n - feito;
        memcpy((char*)dst + feito, s + abs % 2048, (size_t)k);
        feito += k;
    }
    return n;
}

static uint32_t quadro[TA_W * TA_H];

static void grava(const char* pasta, const char* nome) {
    char c[512];
    snprintf(c, sizeof(c), "%s%s.ppm", pasta, nome);
    FILE* f = fopen(c, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", TA_W, TA_H);
    for (int i = 0; i < TA_W * TA_H; i++) {
        unsigned char p[3] = {(unsigned char)(quadro[i] >> 16), (unsigned char)(quadro[i] >> 8), (unsigned char)quadro[i]};
        fwrite(p, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    static TemaSotn tema;
    if (argc < 3 || !(bin = fopen(argv[1], "rb"))) {
        fprintf(stderr, "uso: %s <Track 1>.bin <pasta/>\n", argv[0]);
        return 2;
    }
    if (!tema_sotn_le(&tema, ler, NULL)) {
        fprintf(stderr, "tema: o disco não é o SOTN (USA)\n");
        return 1;
    }
    ta_tema(&tema);
    TaAjustes a = {TA_VIDEO, 1, 0, 0, -1, NULL, "Ajustes: mass:/APPS/SOTN/AJUSTES.TXT", 2};
    ta_desenha(quadro, NULL, &a, 30);
    grava(argv[2], "1_ajustes");
    a.linha = TA_TELA, a.tela = 1, a.idioma = 1, a.segundos = 4;
    ta_desenha(quadro, NULL, &a, 90);
    grava(argv[2], "2_tela_en");
    ta_confirma(quadro, NULL, 1, 0, 7, 10);
    grava(argv[2], "3_confirma");
    TaTrapaca t[] = {{"Vida infinita", 1, 1}, {"Corações infinitos", 0, 1}, {"MP infinito", 1, 1},
                     {"Ouro 999999", 0, 1}, {"Código errado", 0, 0}};
    ta_trapacas(quadro, NULL, t, 5, 1, "TRAPACAS.TXT: 5 da lista", 1, 0, 20);
    grava(argv[2], "4_trapacas");
    ta_apoio(quadro, NULL, 120, 1, &intro_qr[0][0], INTRO_QR_N);
    grava(argv[2], "5_apoio");
    ta_titulo(quadro, NULL, "versão 0.1 beta", 40);
    grava(argv[2], "6_titulo");
    printf("telas: 6 quadros em %s\n", argv[2]);
    return 0;
}
