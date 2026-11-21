// SPDX-License-Identifier: MIT
// Som do port: a SPU do PS1 em software (PsyZ, psyz_spu.c: 24 vozes, reverb,
// música XA/CD do disco) tocada pelo audsrv do kit (kit/som.h).
//
// Uma thread de som, de prioridade maior que a do jogo, é acordada a cada
// VBlank (ps2_tela.c). Ela gera as amostras de 44,1 kHz que passaram desde o
// último VBlank, converte para 48 kHz (a taxa da SPU2: o IOP não precisa
// reamostrar) e manda ao IOP sem esperar. Thread e não "uma vez por quadro do
// jogo" porque o jogo para em carregamentos: com a thread o som continua
// enquanto o jogo lê o pendrive (o EE troca para ela na volta da interrupção).
//
// Trava (Psyz_AudioLock): o libcd do PsyZ trava ao mexer no CD/XA, e esta
// thread trava enquanto puxa as amostras — igual à trava do SDL na versão PC.
// Recursiva: o xa_pull_samples trava de novo dentro da mesma thread.
//
// Inclui o <kernel.h> do ps2sdk: fica no alvo psyz_ps2_os (ver ps2_os.c).
#include <kernel.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "kit/som.h"
#include "ps2_interno.h"

void Psyz_SpuPullSamples(short* out, int numFrames); // psyz/spu.h
extern void* _gp;

#define SAIDA_HZ 48000u
#define ENTRADA_HZ 44100u
// VBlank do NTSC: 60000/1001 Hz. Quadros de 48 kHz por VBlank = 48000*1001/60000
#define VB_NUM (SAIDA_HZ * 1001u)
#define VB_DEN 60000u
// passo do reamostrador em Q16: 44100/48000 (erro de 3 ppm, inaudível)
#define PASSO_Q16 ((ENTRADA_HZ << 16) / SAIDA_HZ)
#define ANEL 8192u      // quadros (L, R) de 48 kHz esperando o IOP (~170 ms)
#define BLOCO 256       // quadros de 44,1 kHz puxados da SPU por vez
#define FOLGA 2400u     // silêncio inicial na fila do IOP (50 ms de atraso)
#define VB_MAX 8u       // depois de ficar parada: no máximo 8 VBlanks de uma vez

volatile int g_Ps2SomThread = -1;

static int16_t anel[ANEL * 2] __attribute__((aligned(64)));
static unsigned anel_ini, anel_n;
static int16_t entrada[BLOCO * 2];
static int entrada_pos = BLOCO, entrada_n = BLOCO;
static int16_t s0[2], s1[2];   // amostras vizinhas do reamostrador
static uint32_t fase;          // Q16 entre s0 e s1
static uint32_t resto_vb;      // fração de quadro de 48 kHz entre VBlanks
static int pausado;
static int silencio_em_voo, comecou;

// estatísticas (lidas pelo LogQuadro do ps2_gpu.c)
static volatile uint32_t est_ciclos, est_acordou, est_descartado, est_ocupado;
static volatile uint32_t est_spu, est_dif; // ciclos na SPU do PsyZ; quadros com L != R

// ---- trava recursiva --------------------------------------------------------
static int trava = -1;
static volatile int dono = -1;
static int profundidade;

void Ps2Som_Travar(void) {
    if (trava < 0) {
        return;
    }
    int eu = GetThreadId();
    if (dono == eu) {
        profundidade++;
        return;
    }
    WaitSema(trava);
    dono = eu;
    profundidade = 1;
}

void Ps2Som_Destravar(void) {
    if (trava < 0 || dono != GetThreadId()) {
        return;
    }
    if (--profundidade == 0) {
        dono = -1;
        SignalSema(trava);
    }
}

void Ps2Som_Pausar(int p) { pausado = p; }

// ---- geração ----------------------------------------------------------------
static void ProximaEntrada(void) {
    if (entrada_pos >= entrada_n) {
        if (pausado) {
            memset(entrada, 0, sizeof(entrada));
        } else {
            uint32_t a, b;
            Ps2Som_Travar();
            __asm__ volatile("mfc0 %0, $9" : "=r"(a));
            Psyz_SpuPullSamples(entrada, BLOCO);
            __asm__ volatile("mfc0 %0, $9" : "=r"(b));
            Ps2Som_Destravar();
            est_spu += b - a;
        }
        entrada_pos = 0;
        entrada_n = BLOCO;
    }
    s0[0] = s1[0];
    s0[1] = s1[1];
    s1[0] = entrada[entrada_pos * 2];
    s1[1] = entrada[entrada_pos * 2 + 1];
    entrada_pos++;
}

// Gera n quadros de 48 kHz no fim do anel; o que não couber é descartado
// (a SPU anda do mesmo jeito, para a música e os efeitos não atrasarem).
static void Produzir(unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        while (fase >= 0x10000u) {
            ProximaEntrada();
            fase -= 0x10000u;
        }
        // (diferença de até 65535) x (fase em Q15) cabe em 32 bits
        int f = (int)(fase >> 1);
        int l = s0[0] + (((s1[0] - s0[0]) * f) >> 15);
        int r = s0[1] + (((s1[1] - s0[1]) * f) >> 15);
        fase += PASSO_Q16;
        est_dif += l != r;
        if (anel_n < ANEL) {
            unsigned p = (anel_ini + anel_n) % ANEL;
            anel[p * 2] = (int16_t)l;
            anel[p * 2 + 1] = (int16_t)r;
            anel_n++;
        } else {
            est_descartado++;
        }
    }
}

// Tira do anel o que o IOP aceitou e manda o próximo lote (sem esperar).
static void Enviar(void) {
    int aceitos = kit_som_concluir();
    if (aceitos < 0) { // o envio anterior ainda não voltou
        est_ocupado++;
        return;
    }
    if (!silencio_em_voo) {
        unsigned a = (unsigned)aceitos > anel_n ? anel_n : (unsigned)aceitos;
        anel_ini = (anel_ini + a) % ANEL;
        anel_n -= a;
    }
    silencio_em_voo = 0;
    if (!comecou) { // folga inicial: a fila do IOP nunca começa vazia
        comecou = 1;
        if (kit_som_mandar_silencio(FOLGA)) {
            silencio_em_voo = 1;
        }
        return;
    }
    if (!anel_n) {
        return;
    }
    unsigned n = anel_n < KIT_SOM_LOTE ? anel_n : KIT_SOM_LOTE;
    unsigned a = ANEL - anel_ini;
    if (a > n) {
        a = n;
    }
    kit_som_mandar(&anel[anel_ini * 2], a, anel, n - a);
}

static uint8_t pilha[64 * 1024] __attribute__((aligned(16)));

static void Laco(void* arg) {
    (void)arg;
    unsigned vb_ult = Ps2Tela_VBlanks();
    for (;;) {
        SleepThread();
        unsigned vb = Ps2Tela_VBlanks();
        unsigned dv = vb - vb_ult;
        vb_ult = vb;
        if (!dv) {
            continue;
        }
        if (dv > VB_MAX) {
            dv = VB_MAX;
        }
        uint32_t t0, t1;
        __asm__ volatile("mfc0 %0, $9" : "=r"(t0));
        resto_vb += dv * VB_NUM;
        unsigned n = resto_vb / VB_DEN;
        resto_vb %= VB_DEN;
        Produzir(n);
        Enviar();
        __asm__ volatile("mfc0 %0, $9" : "=r"(t1));
        est_ciclos += t1 - t0;
        est_acordou++;
    }
}

int Ps2Som_Iniciar(void) {
    static int feito, ok;
    if (feito) {
        return ok;
    }
    feito = 1;
    ee_sema_t s;
    memset(&s, 0, sizeof(s));
    s.init_count = 1;
    s.max_count = 1;
    trava = CreateSema(&s);
    if (trava < 0) {
        printf("ps2: som: sem semáforo\n");
        return 0;
    }
    if (!Ps2Tela_TemVBlank()) {
        printf("ps2: som: sem interrupção de VBlank, som desligado\n");
        return 0;
    }
    if (!kit_som_iniciar((int)SAIDA_HZ)) {
        printf("ps2: som: %s\n", kit_som_estado());
        return 0;
    }
    // prioridade: menor número = mais alta. A thread de som fica acima do jogo.
    ee_thread_status_t st;
    int principal = GetThreadId();
    memset(&st, 0, sizeof(st));
    ReferThreadStatus(principal, &st);
    int prio_jogo = st.current_priority;
    if (prio_jogo < 32) {
        ChangeThreadPriority(principal, 32);
        prio_jogo = 32;
    }
    ee_thread_t t;
    memset(&t, 0, sizeof(t));
    t.func = (void*)Laco;
    t.stack = pilha;
    t.stack_size = sizeof(pilha);
    t.gp_reg = &_gp;
    t.initial_priority = prio_jogo - 8;
    int id = CreateThread(&t);
    if (id < 0 || StartThread(id, NULL) < 0) {
        printf("ps2: som: thread não criada (%d)\n", id);
        return 0;
    }
    g_Ps2SomThread = id; // a partir daqui o VBlank acorda a thread
    printf("ps2: som: %s, thread %d (prioridade %d, jogo %d)\n", kit_som_estado(),
           id, prio_jogo - 8, prio_jogo);
    ok = 1;
    return 1;
}

void Ps2Som_Estatisticas(unsigned* us, unsigned* spu_us, unsigned* acordou,
                         unsigned* descartado, unsigned* ocupado, unsigned* dif) {
    int ligadas = DIntr();
    *us = est_ciclos / 295u; // contador do EE: 294,912 MHz
    *spu_us = est_spu / 295u;
    *acordou = est_acordou;
    *descartado = est_descartado;
    *ocupado = est_ocupado;
    *dif = est_dif;
    est_ciclos = est_acordou = est_descartado = est_ocupado = est_spu = est_dif = 0;
    if (ligadas) {
        EIntr();
    }
}
