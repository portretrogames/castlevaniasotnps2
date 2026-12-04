// SPDX-License-Identifier: MIT
// Telas comuns do kit 0.11 no SOTN (kit/abertura.h): a abertura da Retrogames
// (logomarca em 3D, título, "Apoie o projeto") antes do logo da Konami, igual
// ao Tekken 3. O kit desenha o quadro 320x224 pela CPU; aqui ele vai para a
// tela (Ps2Tela_MostrarRgb), os botões vêm do kit_controle e o som do kit_som.
// Compilado no alvo psyz_ps2_os (includes do ps2sdk).
#include <stdint.h>
#include <stdio.h>
#include "kit/abertura.h"
#include "kit/controle.h"
#include "kit/som.h"
#include "ps2_interno.h"

#define TAXA 48000 // a mesma do ps2_som.c (SAIDA_HZ): o kit_som_iniciar vale uma vez

uint32_t Psyz_OsNowUs(void); // ps2_os.c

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

// Botões seguros agora nos dois controles (o kit_controle dá ativo em 0)
static unsigned Botoes(void* ctx) {
    (void)ctx;
    kit_controle_estado e;
    unsigned b = 0, r = 0;
    for (int p = 0; p < 2; p++) {
        if (kit_controle_ler(p, &e)) {
            b |= 0xFFFFu & ~(unsigned)e.botoes;
        }
    }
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

void Ps2Telas_Abertura(void) {
    static int feita;
    if (feita || g_Ps2SemAbertura) {
        return;
    }
    feita = 1;
    // som antes da thread do ps2_som.c (que só nasce no Psyz_AudioInit): o
    // kit_som_iniciar de lá encontra o audsrv pronto. Sem VBlank, sem som.
    int som = 0;
#ifndef PS2_SEM_SOM
    som = Ps2Tela_TemVBlank() && kit_som_iniciar(TAXA);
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
        .taxa_som = som ? TAXA : 0,
        .som_livre = SomLivre,
        .som_manda = SomManda,
    };
    printf("ps2: abertura do kit (som %s)\n", som ? "ligado" : "desligado");
    Ps2_LogAgora();
    kit_abertura(&a);
    if (som) {
        kit_som_livre(); // sai com a fila do IOP só de silêncio
        kit_som_completar(TAXA / 10);
    }
    printf("ps2: abertura do kit: fim\n");
    Ps2_LogAgora();
}
