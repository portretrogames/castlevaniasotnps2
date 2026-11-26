// SPDX-License-Identifier: MIT
// Runtime do código recompilado (ps2/ferramentas/recomp/recomp.py): funções
// dos overlays do SOTN que o sotn-decomp ainda não passou para C, traduzidas
// instrução por instrução do assembly MIPS do PS1 para C e compiladas para o
// EE. Só no PS2 (ponteiros de 32 bits).
//
// O código traduzido trabalha com os registradores do PS1 em variáveis locais
// (u32) e com uma pilha própria (rc_pilha). Os endereços são os do PS2: os
// símbolos viram os endereços das variáveis do port, e as structs que o código
// lê têm o layout do PS1 no build do PS2 (primitive.h, game.h: Primitive e
// PlayerState). O que sobra do PS1:
//   - scratchpad (0x1F800000): vira o g_Scratchpad do PsyZ;
//   - símbolos que no port não existem com o mesmo nome (pedaços de outro
//     símbolo, como g_Entities_224): rc_apelido acha o símbolo que contém o
//     endereço do PS1 e soma a diferença (as structs têm o mesmo layout).
//
// Chamadas:
//   - de código traduzido para código traduzido: direta (rc_<nome>), com a0..a3
//     e sp passados por rc;
//   - para C (jal/jalr): rc_nativa, com 8 argumentos (a0..a3 e 4 da pilha, que
//     no PS1 começam em sp+16) — no EE (ABI n32) eles vão em a0..a7;
//   - de C para código traduzido: cada função traduzida tem uma "porta" com o
//     nome original (u32 nome(u32 a0..a7)), que monta o quadro na pilha.
#ifndef RECOMP_RT_H
#define RECOMP_RT_H

#include <stdint.h>
#include <stddef.h>

typedef uint8_t u8;
typedef int8_t s8;
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef int32_t s32;
typedef int64_t s64;
typedef uint64_t u64;

typedef struct {
    u32 a0, a1, a2, a3; // argumentos na entrada de uma função traduzida
    u32 v0, v1;         // retorno
    u32 sp;             // pilha do PS1 (topo atual)
} RcEstado;
extern RcEstado rc;

typedef void (*RcFunc)(void);

// endereços: [RC_PISO_RAM, RC_LIMITE_RAM) é memória do PS2 onde o programa
// está (32 MB, sem o kernel); o resto passa pelo rc_traduzir (scratchpad do
// PS1 ou acesso inválido, avisado)
#define RC_PISO_RAM 0x00100000u
#define RC_LIMITE_RAM 0x02000000u
// devolvido quando um símbolo não existe: fora da RAM, então o acesso (mesmo
// com deslocamento) cai no rc_traduzir em vez de estragar outra variável
#define RC_SEM_SIMBOLO 0xDEAD0000u

u8* rc_traduzir(u32 a, int tam);  // endereço do PS1 (scratchpad) -> do PS2
// endereço de roteiro de cena montado pelo código (CS_PTR do C, recomp.py
// achar_cenas) -> ponteiro do PS2 pelas faixas do overlay (CutsceneAddrToPc)
u32 rc_cena(u32 ps1);
u32 rc_nativa(const void* f, u32 a0, u32 a1, u32 a2, u32 a3, u32 sp);
u32 rc_nativa_ind(u32 f, u32 a0, u32 a1, u32 a2, u32 a3, u32 sp,
                  const char* func, u32 ps1); // jalr
u32 rc_entrar(RcFunc f, u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5,
              u32 a6, u32 a7);
void rc_salto_invalido(const char* func, u32 alvo);
void rc_div(s32 n, s32 d, u32* lo, u32* hi);
void rc_divu(u32 n, u32 d, u32* lo, u32* hi);

// símbolo que não existe com o nome do PS1 (pedaço de outro, como
// g_Entities_224): a tabela do overlay tem os símbolos do PS1 em ordem de
// endereço (fracos: os que não existem no port ficam NULL) e o rc_apelido usa
// o mais perto abaixo que existe. Os casos em que isso erra (endereço antes do
// começo de um vetor) vão no apelidos.txt; o conferir.py acusa depois do build.
typedef struct {
    u32 ps1;
    const void* ps2;
} RcCandidato;
u32 rc_apelido(const char* nome, u32 ps1, const RcCandidato* tab, int n);

// Diagnóstico (ps2_compilar.sh CHECA_ALINHAMENTO=1): no PS2 real um lw/sw/lh
// desalinhado dá Address Error e trava o EE; o PCSX2 executa normal. Avisa
// cada endereço desalinhado (um dado do PS1 alinhado que no ELF do PS2 ficou
// num endereço ímpar, por exemplo).
#ifdef PS2_CHECA_ALINHAMENTO
void rc_desalinhado(u32 a, int tam);
#define RC_CHECA(a, tam)                                                       \
    do {                                                                       \
        if (__builtin_expect(((a) & ((u32)(tam) - 1)) != 0, 0)) {              \
            rc_desalinhado((a), (tam));                                        \
        }                                                                      \
    } while (0)
#else
#define RC_CHECA(a, tam) ((void)0)
#endif

static inline u8* RC_P(u32 a, int tam) {
    RC_CHECA(a, tam);
    if (__builtin_expect(a - RC_PISO_RAM < RC_LIMITE_RAM - RC_PISO_RAM, 1)) {
        return (u8*)(uintptr_t)a;
    }
    return rc_traduzir(a, tam);
}

// memória (little endian nos dois)
#define RC_LW(a) (*(u32*)RC_P((a), 4))
#define RC_LH(a) ((u32)(s32) * (s16*)RC_P((a), 2))
#define RC_LHU(a) ((u32) * (u16*)RC_P((a), 2))
#define RC_LB(a) ((u32)(s32) * (s8*)RC_P((a), 1))
#define RC_LBU(a) ((u32) * (u8*)RC_P((a), 1))
#define RC_SW(a, v) (*(u32*)RC_P((a), 4) = (u32)(v))
#define RC_SH(a, v) (*(u16*)RC_P((a), 2) = (u16)(v))
#define RC_SB(a, v) (*(u8*)RC_P((a), 1) = (u8)(v))

// acessos marcados "nulo" no ps2/ferramentas/recomp/conhecidos.txt: ponteiro
// nulo do jogo original. Endereço fora da RAM vai para o lugar descartável
// (leitura dá 0) sem aviso; endereço válido funciona normal.
u8* rc_traduzir_quieto(u32 a, int tam);
static inline u8* RC_PQ(u32 a, int tam) {
    RC_CHECA(a, tam);
    if (__builtin_expect(a - RC_PISO_RAM < RC_LIMITE_RAM - RC_PISO_RAM, 1)) {
        return (u8*)(uintptr_t)a;
    }
    return rc_traduzir_quieto(a, tam);
}
#define RC_LW_NULO(a) (*(u32*)RC_PQ((a), 4))
#define RC_LH_NULO(a) ((u32)(s32) * (s16*)RC_PQ((a), 2))
#define RC_LHU_NULO(a) ((u32) * (u16*)RC_PQ((a), 2))
#define RC_LB_NULO(a) ((u32)(s32) * (s8*)RC_PQ((a), 1))
#define RC_LBU_NULO(a) ((u32) * (u8*)RC_PQ((a), 1))
#define RC_SW_NULO(a, v) (*(u32*)RC_PQ((a), 4) = (u32)(v))
#define RC_SH_NULO(a, v) (*(u16*)RC_PQ((a), 2) = (u16)(v))
#define RC_SB_NULO(a, v) (*(u8*)RC_PQ((a), 1) = (u8)(v))

// lwl/lwr/swl/swr (little endian, como no R3000)
static inline u32 RC_LWL(u32 a, u32 rt) {
    u32 s = a & 3;
    u32 w = RC_LW(a & ~3u);
    return (rt & (0x00FFFFFFu >> (s * 8))) | (w << (24 - s * 8));
}
static inline u32 RC_LWR(u32 a, u32 rt) {
    u32 s = a & 3;
    u32 w = RC_LW(a & ~3u);
    return (rt & ~(0xFFFFFFFFu >> (s * 8))) | (w >> (s * 8));
}
static inline void RC_SWL(u32 a, u32 rt) {
    u32 s = a & 3;
    u32 p = a & ~3u;
    u32 w = RC_LW(p);
    RC_SW(p, (w & ~(0xFFFFFFFFu >> (24 - s * 8))) | (rt >> (24 - s * 8)));
}
static inline void RC_SWR(u32 a, u32 rt) {
    u32 s = a & 3;
    u32 p = a & ~3u;
    u32 w = RC_LW(p);
    RC_SW(p, (w & ~(0xFFFFFFFFu << (s * 8))) | (rt << (s * 8)));
}

// %hi/%lo de um endereço (o par lui + addiu/lw volta ao endereço)
#define RC_HI(a) ((((u32)(a)) + 0x8000u) & 0xFFFF0000u)
#define RC_LO(a) ((u32)(s32)(s16)((u32)(a) & 0xFFFFu))

#define RC_END(s) ((u32)(uintptr_t)(s))

#endif
