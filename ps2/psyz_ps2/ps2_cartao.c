// SPDX-License-Identifier: MIT
// Memory card do jogo no PS2. O SOTN usa o cartão do PS1 por arquivos
// ("bu00:BASLUS-00067DRAX00", firstfile/nextfile, erase, format); no PC o
// PsyZ grava isso numa pasta bu00/ (no PS2, no pendrive). Aqui o cartão do
// PS1 é imitado na RAM (cartao_ps1.c, cópia do port do Tekken 3: uma imagem
// de 128 KB no formato .mcr/.mcd dos emuladores) e guardado no memory card
// do PS2 da porta 1, em mc0:/SOTNPS2/SOTN.MCR, com o icon.sys e o ícone 3D
// (cartao_icone.h, ferramentas/gerar_icone.py).
//
// Na partida a imagem é lida (ou começa formatada, se ainda não há). Depois
// que o jogo grava algo e fica ~1 s sem gravar, uma cópia vai para o memory
// card do PS2 em etapas (kit_cartao_passo, uma por quadro: o jogo não para).
// Sem memory card do PS2 na porta 1 o jogo vê a porta vazia. A porta 2 do
// PS1 ("bu10:") fica sempre vazia.
//
// As chamadas vêm do plat_unix.c do PsyZ (patch, só no PS2) e do VSync
// (ps2_gpu.c). Tudo na thread do jogo.
#include <stdio.h>
#include <string.h>

#include "cartao_icone.h"
#include "cartao_ps1.h"
#include "kit/cartao.h"
#include "ps2_interno.h"

#define PASTA "SOTNPS2"
#define IMAGEM "SOTN.MCR"
#define QUIETO_QUADROS 60u
#define TENTATIVAS 3
#define FD_BASE 0x4000 // fds do cartão: longe dos do newlib

static uint8_t copia[MC_TAM] __attribute__((aligned(64)));
static uint8_t icone_lido[sizeof(kSotnIconeSys)] __attribute__((aligned(64)));
static unsigned salvo, visto, quieto;
static int precisa_icone, falhas, gravando;
static int recuperar; // a imagem veio de ~SOTN.MCR: regravar SOTN.MCR direto

void Ps2Cartao_Iniciar(void) {
    int r, r2;
    g_mc_presente = 0;
    if (!kit_cartao_iniciar() || !kit_cartao_tem(0)) {
        printf("cartao: sem memory card do PS2 na porta 1 (o jogo ve a porta "
               "vazia)\n");
        return;
    }
    r = kit_cartao_ler(0, "/" PASTA "/" IMAGEM, g_mc_imagem, MC_TAM);
    if (r == MC_TAM && mc_valida(g_mc_imagem)) {
        printf("cartao: %s/%s lido\n", PASTA, IMAGEM);
    } else {
        // sem o arquivo, curto ou estranho: a gravação pode ter parado depois
        // de ~SOTN.MCR (completo) ficar pronto (kit/cartao.h)
        r2 = kit_cartao_ler(0, "/" PASTA "/~" IMAGEM, g_mc_imagem, MC_TAM);
        if (r2 == MC_TAM && mc_valida(g_mc_imagem)) {
            printf("cartao: usando ~%s (gravacao interrompida): regravando "
                   "%s\n",
                   IMAGEM, IMAGEM);
            recuperar = 1;
            r = MC_TAM;
        } else if (r == -4 && (r2 == -4 || (r2 >= 0 && r2 < MC_TAM))) {
            r = -4; // nada, ou só o 1º save interrompido no meio: cartão novo
        } else {
            r = -1; // algo ilegível: não mexe
        }
    }
    if (r == -4) {
        printf("cartao: sem save ainda: cartao novo (gravado quando o jogo "
               "salvar)\n");
        mc_formatar(g_mc_imagem);
    } else if (r != MC_TAM) {
        // erro de leitura ou imagem estranha: não arrisca gravar por cima de
        // um save que pode estar bom; nesta partida o jogo vê a porta vazia
        printf("cartao: %s/%s ilegivel (%d): memory card desligado nesta "
               "partida\n",
               PASTA, IMAGEM, r);
        return;
    }
    // ícone ausente ou de outra versão do desenho: grava junto do próximo save
    r = kit_cartao_ler(0, "/" PASTA "/icon.sys", icone_lido,
                       (int)sizeof(icone_lido));
    precisa_icone = r != (int)sizeof(kSotnIconeSys) ||
                    memcmp(icone_lido, kSotnIconeSys, sizeof(kSotnIconeSys));
    g_mc_presente = 1;
    salvo = visto = g_mc_mudou;
    if (recuperar) {
        salvo--; // grava logo, direto em SOTN.MCR (ver Ps2Cartao_Quadro)
    }
}

// Uma vez por quadro (VSync do jogo).
void Ps2Cartao_Quadro(void) {
    kit_cartao_arquivo a[3];
    int n = 0;
    kit_cartao_passo();
    if (!g_mc_presente) {
        return;
    }
    if (gravando && !kit_cartao_ocupado()) {
        gravando = 0;
        if (kit_cartao_resultado() == 1) {
            printf("cartao: gravado no memory card do PS2\n");
            precisa_icone = 0;
            falhas = 0;
        } else if (++falhas < TENTATIVAS) {
            salvo--; // tenta de novo depois
        } else {
            printf("cartao: desisti de gravar depois de %d falhas\n", falhas);
        }
    }
    if (g_mc_mudou != visto) {
        visto = g_mc_mudou;
        quieto = 0;
        return;
    }
    if (g_mc_mudou == salvo || gravando ||
        (++quieto < QUIETO_QUADROS && !recuperar)) {
        return;
    }
    memset(a, 0, sizeof(a));
    memcpy(copia, g_mc_imagem, MC_TAM);
    if (precisa_icone) {
        a[n].nome = "icon.sys";
        a[n].dados = kSotnIconeSys;
        a[n].tam = (int)sizeof(kSotnIconeSys);
        n++;
        a[n].nome = SOTN_ICONE_NOME;
        a[n].dados = kSotnIcone;
        a[n].tam = (int)sizeof(kSotnIcone);
        n++;
    }
    // recuperação: ~SOTN.MCR é a única cópia boa; SOTN.MCR é gravado direto
    a[n].nome = IMAGEM;
    a[n].dados = copia;
    a[n].tam = MC_TAM;
    a[n].direto = recuperar;
    n++;
    if (kit_cartao_gravar(0, PASTA, a, n)) {
        gravando = 1;
        salvo = g_mc_mudou;
        recuperar = 0;
    }
}

// ---- chamadas do PsyZ (plat_unix.c, libcard.c) ----

// Porta do PS1 de "buPC:..." (P = porta, C = cartão do multitap), -1 se o
// caminho não é do memory card.
static int Porta(const char* caminho) {
    if (!caminho || caminho[0] != 'b' || caminho[1] != 'u' || !caminho[2] ||
        !caminho[3] || caminho[4] != ':') {
        return -1;
    }
    if (caminho[2] < '0' || caminho[2] > '1' || caminho[3] != '0') {
        return 9; // multitap ou porta inválida: nunca há cartão
    }
    return caminho[2] - '0';
}

int Ps2Cartao_E(const char* caminho) { return Porta(caminho) >= 0; }

int Ps2Cartao_Presente(int porta) { return porta == 0 && g_mc_presente; }

int Ps2Cartao_Abrir(const char* caminho, int modo) {
    int fd;
    if (!Ps2Cartao_Presente(Porta(caminho))) {
        return -1;
    }
    fd = mc_abrir(caminho + 5, (uint32_t)modo);
    return fd < 0 ? -1 : FD_BASE + fd;
}

int Ps2Cartao_Fd(int fd) { return fd >= FD_BASE && fd < FD_BASE + MC_FDS; }

long Ps2Cartao_Ler(int fd, void* buf, long n) {
    return n < 0 ? -1 : mc_ler(fd - FD_BASE, buf, (uint32_t)n);
}

int Ps2Cartao_Escrever(int fd, const void* buf, int n) {
    return n < 0 ? -1 : mc_escrever(fd - FD_BASE, buf, (uint32_t)n);
}

long Ps2Cartao_Posicionar(int fd, long pos, int de) {
    if (de != 0 && de != 1) {
        return -1; // SEEK_END: a BIOS do PS1 também não tem
    }
    return mc_posicionar(fd - FD_BASE, (int32_t)pos, de);
}

int Ps2Cartao_Fechar(int fd) {
    return mc_fechar(fd - FD_BASE) < 0 ? -1 : 0;
}

// entrada: os 0x28 bytes da DIRENTRY da BIOS (nome[20], attr, tamanho,
// próximo, bloco inicial, sistema)
int Ps2Cartao_Primeiro(const char* caminho, unsigned char entrada[0x28]) {
    if (!Ps2Cartao_Presente(Porta(caminho))) {
        return 0;
    }
    return mc_primeiro(caminho + 5, entrada);
}

int Ps2Cartao_Proximo(unsigned char entrada[0x28]) {
    return mc_proximo(entrada);
}

int Ps2Cartao_Apagar(const char* caminho) {
    if (!Ps2Cartao_Presente(Porta(caminho))) {
        return 0;
    }
    return mc_apagar(caminho + 5);
}

int Ps2Cartao_Formatar(const char* caminho) {
    if (!Ps2Cartao_Presente(Porta(caminho))) {
        return 0;
    }
    mc_formatar_cartao();
    return 1;
}
