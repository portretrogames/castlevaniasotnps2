// SPDX-License-Identifier: MIT
// Telas comuns do kit no SOTN: a abertura da Retrogames (kit/abertura.h, 0.11:
// logomarca em 3D, título, "Apoie o projeto") antes do logo da Konami, igual ao
// Tekken 3, e a tela de erro quando falta um arquivo (kit/ajustes.h, 0.12). O
// kit desenha o quadro 320x224 pela CPU; aqui ele vai para a tela
// (Ps2Tela_MostrarRgb), os botões vêm do kit_controle e o som do kit_som.
// Compilado no alvo psyz_ps2_os (includes do ps2sdk).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit/abertura.h"
#include "kit/ajustes.h"
#include "kit/controle.h"
#include "kit/som.h"
#include "kit/trapacas.h"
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
    static const KitAjustesJogo j = {"CASTLEVANIA SOTN", "SOTN", "SOTNPS2", 1, 1};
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

// A tela de erro do kit até X/START; sem controle, volta sozinha ao carregador
// depois de 60 s pelo relógio (como no Tekken; contar quadros esticaria com o
// contador de VBlank parado)
typedef struct {
    const char* arquivo; // erro de arquivo (kit_ajustes_erro_disco)...
    const char* detalhe;
    const char* titulo;  // ...ou título e linhas (kit_ajustes_erro)
    const char* const* linhas;
    int n;
} Erro;

static void TelaDeErro(const Erro* e) {
    enum { W = KIT_ABERTURA_W, H = KIT_ABERTURA_H };
    Ps2_LogAgora();
    Ps2Gpu_IniciarTela();
    uint32_t* q = Ps2Tela_QuadroRgb(); // fixo: nada de alocar (revisão)
    JogoDoKit();
    // só vale o botão apertado depois que a tela apareceu
    unsigned antes = 0xFFFFu;
    uint32_t t0 = Psyz_OsNowUs();
    for (int f = 0; Psyz_OsNowUs() - t0 < 60000000u; f++) {
        unsigned b = Segurando();
        if ((b & ~antes) & (KIT_BOTAO_START | KIT_BOTAO_X)) {
            break;
        }
        antes = b;
        Silencio();
        if (e->arquivo) {
            kit_ajustes_erro_disco(q, msx, 0, e->arquivo, e->detalhe, f);
        } else {
            kit_ajustes_erro(q, msx, e->titulo, e->linhas, e->n, f);
        }
        Mostra(NULL, q, 128);
    }
    memset(q, 0, sizeof(uint32_t) * W * H);
    Mostra(NULL, q, 128); // sai com a tela em preto
}

int Ps2Telas_ListaTrapacas(void* trapacas, const char* lugar) {
    enum { W = KIT_ABERTURA_W, H = KIT_ABERTURA_H };
    Trapacas* t = trapacas;
    static FormatoTrapaca itens[TRAPACA_MAX];
    uint32_t* q = Ps2Tela_QuadroRgb(); // fixo: nada de alocar no meio do jogo (revisão)
    JogoDoKit();
    int marcada = 0, mudou = 0;
    unsigned antes = Segurando(); // o L2+R2+SELECT que abriu continua apertado
    uint32_t parado = Psyz_OsNowUs();
    for (int f = 0;; f++) {
        unsigned b = Segurando(), novos = b & ~antes;
        antes = b;
        if (novos) {
            parado = Psyz_OsNowUs();
        }
        if (novos & (KIT_BOTAO_START | KIT_BOTAO_CIRCULO)) {
            break; // a tela diz "O: volta ao jogo"
        }
        if (Psyz_OsNowUs() - parado > 60000000u) {
            break; // um minuto sem tocar em nada: volta ao jogo
        }
        if ((novos & KIT_BOTAO_CIMA) && marcada > 0) {
            marcada--;
        }
        if ((novos & KIT_BOTAO_BAIXO) && marcada < t->n - 1) {
            marcada++;
        }
        if ((novos & KIT_BOTAO_X) && marcada < t->n && t->t[marcada].codigos > 0) {
            t->t[marcada].ligada = !t->t[marcada].ligada;
            mudou = 1;
        }
        for (int i = 0; i < t->n; i++) {
            itens[i].nome = t->t[i].nome;
            itens[i].ligada = t->t[i].ligada;
            itens[i].valida = t->t[i].codigos > 0;
        }
        ListaTrapacas l = {itens, t->n, marcada, 0,
                           lugar[0] ? lugar : "lista padrao (troque com o TRAPACAS.TXT)", true};
        // sem Silencio(): no jogo a thread do ps2_som.c manda o silêncio
        // (Ps2Som_Pausar) e ela usa o envio sem esperar, que não se mistura
        kit_ajustes_trapacas(q, msx, &l, f, NULL);
        Mostra(NULL, q, 128);
    }
    // o jogo não pode receber o O/START que fechou a lista: espera soltar (até 2 s)
    uint32_t t0 = Psyz_OsNowUs();
    ListaTrapacas l = {itens, t->n, marcada, 0, "", true};
    for (int f = 0; Segurando() && Psyz_OsNowUs() - t0 < 2000000u; f++) {
        // o buffer foi convertido no lugar ao mostrar: desenha de novo
        l.lugar = lugar[0] ? lugar : "lista padrao (troque com o TRAPACAS.TXT)";
        kit_ajustes_trapacas(q, msx, &l, f, NULL);
        Mostra(NULL, q, 128);
    }
    return mudou;
}

void Ps2Telas_Erro(const char* arquivo, const char* detalhe) {
    printf("ps2: tela de erro: falta %s (%s)\n", arquivo, detalhe ? detalhe : "-");
    Erro e = {arquivo, detalhe, NULL, NULL, 0};
    TelaDeErro(&e);
}

void Ps2Telas_ErroIso(void) {
    static const char* const linhas[] = {
        "Esta ISO nao tem o disco do jogo",
        "(DISK1.CUE, DISK1.BIN, DISK1_2.BIN).",
        "",
        "Faca a ISO de novo pelo Criador do port",
        "com o seu disco do Castlevania (USA).",
        "X ou START: volta",
    };
    printf("ps2: tela de erro: ISO sem o disco\n");
    Erro e = {NULL, NULL, "ISO SEM O JOGO", linhas, (int)(sizeof(linhas) / sizeof(linhas[0]))};
    TelaDeErro(&e);
}
