/* perfil.c - ver include/kit/perfil.h (0.24.0; origem: Coletânea DK, ps2/perfil_ee.c, 17/12/2026) */
#include <kernel.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <timer.h>
#include "kit/perfil.h"

extern char _ftext[], _etext[];
extern void *_gp;

volatile int kit_perfil_zona;
static int s_so_zona = -1;
static uint16_t *s_baldes;
static uint32_t s_ini, s_tam, s_nbaldes, s_alvo;
static volatile uint32_t s_total, s_fora, s_ultima_fora;
static int s_sema = -1, s_ligado;
static uint8_t s_pilha[16 * 1024] __attribute__((aligned(16)));

static int trata(int causa, void *arg, void *onde)
{
    (void)causa; (void)arg;
    const uint32_t epc = (uint32_t)(uintptr_t)onde;   /* AddIntcHandler2: onde o EE estava */
    *T1_MODE |= (1u << 10);                            /* EQUF: limpa o pedido */
    if (s_so_zona >= 0 && kit_perfil_zona != s_so_zona) { ExitHandler(); return 0; }
    const uint32_t d = epc - s_ini;
    if (d < s_tam) {
        uint16_t *b = &s_baldes[d >> 6];
        if (*b != 0xffffu) (*b)++;
    } else {
        s_fora++;
        s_ultima_fora = epc;
    }
    if (++s_total == s_alvo) {
        *T1_MODE = 0;
        iSignalSema(s_sema);
    }
    ExitHandler();
    return 0;
}

static void mostra(void *arg)
{
    (void)arg;
    WaitSema(s_sema);
    DisableIntc(INTC_TIM1);
    printf("PERFIL: %u amostras (%u fora do codigo, ultima fora %08x)\n", (unsigned)s_total,
           (unsigned)s_fora, (unsigned)s_ultima_fora);
    for (int k = 0; k < KIT_PERFIL_LINHAS; k++) {
        uint32_t mi = 0, mv = 0;
        for (uint32_t i = 0; i < s_nbaldes; i++)
            if (s_baldes[i] > mv) { mv = s_baldes[i]; mi = i; }
        if (!mv) break;
        printf("PERFIL: %08x %u %u.%u%%\n", (unsigned)(s_ini + (mi << 6)), (unsigned)mv,
               (unsigned)(mv * 100u / s_total), (unsigned)(mv * 1000u / s_total % 10u));
        s_baldes[mi] = 0;
    }
    printf("PERFIL: fim\n");
    ExitDeleteThread();
}

void kit_perfil_so_zona(int n) { s_so_zona = n; }
unsigned kit_perfil_total(void) { return s_total; }

int kit_perfil_liga(unsigned amostras)
{
    if (s_ligado || !amostras) return -1;
    s_ini = (uint32_t)(uintptr_t)_ftext & ~63u;
    s_tam = ((uint32_t)(uintptr_t)_etext - s_ini + 63u) & ~63u;
    s_nbaldes = s_tam >> 6;
    s_baldes = (uint16_t *)malloc(s_nbaldes * sizeof *s_baldes);
    if (!s_baldes) { printf("PERFIL: sem memoria para %u baldes\n", (unsigned)s_nbaldes); return -1; }
    memset(s_baldes, 0, s_nbaldes * sizeof *s_baldes);
    s_total = s_fora = 0;
    s_alvo = amostras;
    ee_sema_t sm = {0};
    sm.init_count = 0;
    sm.max_count = 1;
    s_sema = CreateSema(&sm);
    /* o jogo desce para a prioridade 64; a thread do perfil (32) entra assim que acordar */
    ChangeThreadPriority(GetThreadId(), 64);
    ee_thread_t t = {0};
    t.func = (void *)mostra;
    t.stack = s_pilha;
    t.stack_size = sizeof s_pilha;
    t.gp_reg = &_gp;
    t.initial_priority = 32;
    const int id = CreateThread(&t);
    StartThread(id, NULL);
    *T1_MODE = 0;
    *T1_COUNT = 0;
    *T1_COMP = 288;                                    /* BUSCLK/256 = 576 kHz: 2000 amostras/s */
    const int h = AddIntcHandler2(INTC_TIM1, trata, 0, NULL);
    EnableIntc(INTC_TIM1);
    *T1_MODE = 2u | (1u << 6) | (1u << 7) | (1u << 8) | (1u << 10);   /* CLKS, ZRET, CUE, CMPE */
    s_ligado = 1;
    printf("PERFIL: ligado (%08x..%08x, %u baldes, sema %d, thread %d, tratador %d)\n", (unsigned)s_ini,
           (unsigned)(s_ini + s_tam), (unsigned)s_nbaldes, s_sema, id, h);
    return 0;
}
