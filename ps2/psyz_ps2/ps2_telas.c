// SPDX-License-Identifier: MIT
// Telas comuns do kit no SOTN: a abertura da Retrogames (kit/abertura.h, 0.11:
// logomarca em 3D, título, "Apoie o projeto") antes do logo da Konami, igual ao
// Tekken 3, e a tela de erro quando falta um arquivo (kit/ajustes.h, 0.12). O
// kit desenha o quadro 320x224 pela CPU; aqui ele vai para a tela
// (Ps2Tela_MostrarRgb), os botões vêm do kit_controle e o som do kit_som.
// Compilado no alvo psyz_ps2_os (includes do ps2sdk).
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit/abertura.h"
#include "kit/ajustes.h"
#include "kit/controle.h"
#include "kit/som.h"
#include "ps2_interno.h"
#include "psyz/os.h" // Psyz_OsNowUs

extern unsigned char msx[]; // fonte 8x8 da libdebug do PS2SDK (-ldebug)

// Um quadro por VBlank, como o kit pede: espera o próximo VBlank e só então
// manda o quadro (tela de buffer único: desenhar no meio da varredura rasga).
// O contador cai no relógio do EE sem a interrupção; 50 ms de prazo para um
// contador parado não segurar o boot (revisão).
static void Mostra(void* ctx, uint32_t* q, int brilho) {
    (void)ctx;
    unsigned v = Ps2Tela_VBlanks();
    uint32_t t0 = Psyz_OsNowUs();
    while (Ps2Tela_VBlanks() == v && Psyz_OsNowUs() - t0 < 50000u) {
    }
    Ps2Tela_MostrarRgb(q, KIT_ABERTURA_W, KIT_ABERTURA_H, brilho);
}

// Botões seguros agora nos dois controles, ativo em 1 (o kit_controle dá ativo em 0)
static unsigned Segurando(void) {
    kit_controle_estado e;
    unsigned b = 0;
    for (int p = 0; p < 2; p++) {
        if (kit_controle_ler(p, &e)) {
            b |= 0xFFFFu & ~(unsigned)e.botoes;
        }
    }
    return b;
}

static unsigned Botoes(void* ctx) {
    (void)ctx;
    unsigned b = Segurando(), r = 0;
    if (b & KIT_BOTAO_START) {
        r |= KIT_ABERTURA_START;
    }
    if (b & KIT_BOTAO_X) {
        r |= KIT_ABERTURA_X;
    }
    return r;
}

static int SomLivre(void* ctx) {
    (void)ctx;
    return (int)kit_som_livre();
}

static void SomManda(void* ctx, const int16_t* estereo, int quadros) {
    (void)ctx;
    if (quadros > 0) {
        kit_som_enviar(estereo, (unsigned)quadros);
    }
}

// Silêncio no lugar livre: o IOP repete o que ficou na fila se nada chega
static void Silencio(void) {
    if (kit_som_pronto()) {
        kit_som_livre();
        kit_som_completar(PS2_SOM_HZ / 10);
    }
}

// O que muda de port para port nas telas do kit (nome, pasta do pendrive e do
// memory card; o SOTN não tem 16:9)
static void JogoDoKit(void) {
    static const KitAjustesJogo j = {"CASTLEVANIA SOTN", "SOTN", "SOTNPS2", 1};
    kit_ajustes_jogo(&j);
}

void Ps2Telas_Abertura(void) {
    static int feita;
    if (feita || g_Ps2SemAbertura) {
        return;
    }
    feita = 1;
    // som antes da thread do ps2_som.c (que só nasce no Psyz_AudioInit, na
    // mesma thread, depois do primeiro VSync): o kit_som_iniciar de lá encontra
    // o audsrv pronto. Sem VBlank, sem som.
    int som = 0;
#ifndef PS2_SEM_SOM
    som = Ps2Tela_TemVBlank() && kit_som_iniciar((int)PS2_SOM_HZ);
#endif
    KitAbertura a = {
        .titulo1 = "Castlevania",
        .titulo2 = "Symphony of the Night",
        .versao = Ps2_VersaoCurta(),
        .apoio3 = NULL,
        .apoio4 = NULL,
        .ctx = NULL,
        .mostra = Mostra,
        .botoes = Botoes,
        .taxa_som = som ? (int)PS2_SOM_HZ : 0,
        .som_livre = SomLivre,
        .som_manda = SomManda,
    };
    JogoDoKit();
    printf("ps2: abertura do kit (som %s)\n", som ? "ligado" : "desligado");
    Ps2_LogAgora();
    kit_abertura(&a);
    Silencio(); // sai com a fila do IOP só de silêncio
    printf("ps2: abertura do kit: fim\n");
    Ps2_LogAgora();
}

void Ps2Telas_Erro(const char* arquivo, const char* detalhe) {
    enum { W = KIT_ABERTURA_W, H = KIT_ABERTURA_H };
    printf("ps2: tela de erro: falta %s (%s)\n", arquivo, detalhe ? detalhe : "-");
    Ps2_LogAgora();
    Ps2Gpu_IniciarTela();
    uint32_t* q = memalign(64, sizeof(uint32_t) * W * H);
    if (!q) {
        return;
    }
    JogoDoKit();
    // só vale o botão apertado depois que a tela apareceu; sem controle, volta
    // sozinha ao carregador depois de ~60 s (como no Tekken)
    unsigned antes = 0xFFFFu;
    for (int f = 0; f < 60 * 60; f++) {
        unsigned b = Segurando();
        if ((b & ~antes) & (KIT_BOTAO_START | KIT_BOTAO_X)) {
            break;
        }
        antes = b;
        Silencio();
        kit_ajustes_erro_disco(q, msx, 0, arquivo, detalhe, f);
        Mostra(NULL, q, 128);
    }
    memset(q, 0, sizeof(uint32_t) * W * H);
    Mostra(NULL, q, 128); // sai com a tela em preto
    free(q);
}
