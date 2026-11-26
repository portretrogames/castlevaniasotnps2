// SPDX-License-Identifier: MIT
// Runtime do código recompilado: ver recomp_rt.h.
#include "recomp_rt.h"
#include <stdio.h>

extern u8 g_Scratchpad[]; // scratchpad.h (PsyZ): 0x400 bytes
#define SCRATCH_PS1 0x1F800000u
#define SCRATCH_TAM 0x400u

#define PILHA_TAM (128 * 1024)
static u32 pilha[PILHA_TAM / 4] __attribute__((aligned(16)));

RcEstado rc = {.sp = (u32)(uintptr_t)&pilha[PILHA_TAM / 4] - 64};

static u32 lixo[4]; // destino de acessos inválidos (avisados)

// avisos do runtime: no máximo 16 de cada tipo (o jogo chama a 60 Hz)
#define AVISO(...)                                                             \
    do {                                                                       \
        static int avisos_;                                                    \
        if (avisos_ < 16) {                                                    \
            avisos_++;                                                         \
            printf(__VA_ARGS__);                                               \
        }                                                                      \
    } while (0)

u8* rc_traduzir(u32 a, int tam) {
    if (a - SCRATCH_PS1 < SCRATCH_TAM && a - SCRATCH_PS1 + tam <= SCRATCH_TAM) {
        return g_Scratchpad + (a - SCRATCH_PS1);
    }
    // quem acessou (endereço no ELF: addr2line -f -e sotn.elf <endereço>)
    AVISO("rc: acesso a endereço inválido 0x%08X (%d bytes) em %p\n",
          (unsigned)a, tam, __builtin_return_address(0));
    return (u8*)lixo;
}

#ifdef PS2_CHECA_ALINHAMENTO
void rc_desalinhado(u32 a, int tam) {
    // cada endereço uma vez (até 64): para achar o símbolo com nm no ELF
    static u32 vistos[64];
    static int n;
    for (int i = 0; i < n; i++) {
        if (vistos[i] == a) {
            return;
        }
    }
    if (n < 64) {
        vistos[n++] = a;
        printf("rc: acesso desalinhado 0x%08X (%d bytes)\n", (unsigned)a, tam);
    }
}
#endif

u8* CutsceneAddrToPcTalvez(u32 psxAddr); // src/pc/cutscene_pc.c (patch PS2)

u32 rc_cena(u32 ps1) {
    // CS_PTR soma 0x100000 à palavra do roteiro (0x0000..0xFFFFF)
    u8* p = ps1 - 0x00100000u < 0x00100000u ? CutsceneAddrToPcTalvez(ps1) : NULL;
    if (!p) {
        // fora das faixas: endereço que não é da RAM do PS2 (o acesso cai
        // no rc_traduzir, avisa e lê lixo) em vez de ler o próprio programa
        AVISO("rc: endereço de cena 0x%08X fora das faixas do overlay "
              "(recomp/cenas.txt?) em %p\n",
              (unsigned)ps1, __builtin_return_address(0));
        return RC_SEM_SIMBOLO;
    }
    return (u32)(uintptr_t)p;
}

u8* rc_traduzir_quieto(u32 a, int tam) {
    if (a - SCRATCH_PS1 < SCRATCH_TAM && a - SCRATCH_PS1 + tam <= SCRATCH_TAM) {
        return g_Scratchpad + (a - SCRATCH_PS1);
    }
    lixo[0] = 0; // leitura de ponteiro nulo dá 0 (o que sobrou de uma gravação, não)
    return (u8*)lixo;
}

typedef u32 (*Nativa8)(u32, u32, u32, u32, u32, u32, u32, u32);

// argumento para C que aponta para o scratchpad do PS1 (ex.: o rbo6 chama
// RotMatrix(0x1F800040, 0x1F800000)): vira o g_Scratchpad. No PS2,
// 0x1F800000 é área de hardware: o console real dá erro de barramento (o
// PCSX2 ignora o acesso), então isso não pode chegar cru ao C.
static inline u32 ArgNativo(u32 a) {
    if (a - SCRATCH_PS1 < SCRATCH_TAM)
        return (u32)(uintptr_t)(g_Scratchpad + (a - SCRATCH_PS1));
    return a;
}

u32 rc_nativa(const void* f, u32 a0, u32 a1, u32 a2, u32 a3, u32 sp) {
    u32 salvo = rc.sp;
    u32 r;
    // 4 palavras de 4 bytes: alinhamento de 4 basta (com 16 o CHECA_ALINHAMENTO
    // acusava esta leitura em toda chamada ao C; a pilha do rc nunca é scratchpad)
    u32* p = (u32*)RC_P(sp + 16, 4);
    if ((uintptr_t)f >= RC_LIMITE_RAM || (uintptr_t)f < RC_PISO_RAM ||
        ((uintptr_t)f & 3)) {
        AVISO("rc: chamada a endereço inválido %p\n", f);
        return 0;
    }
    // o C chamado pode chamar código traduzido de volta: a pilha continua
    // abaixo do quadro de quem chamou
    rc.sp = sp;
    r = ((Nativa8)f)(ArgNativo(a0), ArgNativo(a1), ArgNativo(a2),
                     ArgNativo(a3), ArgNativo(p[0]), ArgNativo(p[1]),
                     ArgNativo(p[2]), ArgNativo(p[3]));
    rc.sp = salvo;
    return r;
}

u32 rc_nativa_ind(u32 f, u32 a0, u32 a1, u32 a2, u32 a3, u32 sp,
                  const char* func, u32 ps1) {
    if (f >= RC_LIMITE_RAM || f < RC_PISO_RAM || (f & 3)) {
        AVISO("rc: %s (0x%08X): jalr para 0x%08X\n", func, (unsigned)ps1,
              (unsigned)f);
        return 0;
    }
    return rc_nativa((const void*)(uintptr_t)f, a0, a1, a2, a3, sp);
}

u32 rc_entrar(RcFunc f, u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5,
              u32 a6, u32 a7) {
    // quadro de quem chama, como no PS1: 16 bytes para a0..a3, depois os
    // argumentos 5 a 8
    u32 sp = (rc.sp - 32) & ~7u;
    u32* q = (u32*)(uintptr_t)sp;
    u32 salvo = rc.sp;
    // folga de 4 KB para os quadros das funções traduzidas chamadas daqui
    if (sp < (u32)(uintptr_t)pilha + 4096) {
        AVISO("rc: pilha do código traduzido esgotada\n");
        return 0;
    }
    q[4] = a4, q[5] = a5, q[6] = a6, q[7] = a7;
    rc.a0 = a0, rc.a1 = a1, rc.a2 = a2, rc.a3 = a3;
    rc.sp = sp;
    f();
    rc.sp = salvo;
    return rc.v0;
}

void rc_salto_invalido(const char* func, u32 alvo) {
    AVISO("rc: %s: salto para 0x%08X fora da tabela\n", func, (unsigned)alvo);
}

// divisão do R3000: por zero e INT_MIN / -1 não param o processador
void rc_div(s32 n, s32 d, u32* lo, u32* hi) {
    if (d == 0) {
        *lo = n >= 0 ? 0xFFFFFFFFu : 1;
        *hi = (u32)n;
    } else if (n == (s32)0x80000000 && d == -1) {
        *lo = 0x80000000u;
        *hi = 0;
    } else {
        *lo = (u32)(n / d);
        *hi = (u32)(n % d);
    }
}

void rc_divu(u32 n, u32 d, u32* lo, u32* hi) {
    if (d == 0) {
        *lo = 0xFFFFFFFFu;
        *hi = n;
    } else {
        *lo = n / d;
        *hi = n % d;
    }
}

u32 rc_apelido(const char* nome, u32 ps1, const RcCandidato* tab, int n) {
    // último da tabela com endereço <= ps1; dali para baixo, o primeiro que
    // existe no port (até 256 KB abaixo, como no recomp.py)
    int ini = 0, fim = n;
    while (ini < fim) {
        int m = (ini + fim) / 2;
        if (tab[m].ps1 <= ps1) {
            ini = m + 1;
        } else {
            fim = m;
        }
    }
    for (int i = ini - 1; i >= 0 && ps1 - tab[i].ps1 < 0x40000u; i--) {
        if (tab[i].ps2) {
            return (u32)(uintptr_t)tab[i].ps2 + (ps1 - tab[i].ps1);
        }
    }
    AVISO("rc: símbolo %s (0x%08X) não existe no port\n", nome, (unsigned)ps1);
    return RC_SEM_SIMBOLO;
}
