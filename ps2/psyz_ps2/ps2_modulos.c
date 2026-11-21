// SPDX-License-Identifier: MIT
// Psyz_ModuleOpen/Close no PS2: procura o overlay na tabela (todos estão
// ligados no ELF) em vez de abrir um .so/.prx.
//
// Reabrir um overlay: no PS1, entrar de novo numa área lê o overlay do CD, e
// os dados dele voltam ao valor inicial (no PC o dlclose/dlopen faz o mesmo).
// Aqui o overlay está sempre na RAM, então na 2ª abertura em diante:
//   - o .data (seção mdata_<nome>) é lido de novo do próprio ELF, no arquivo;
//   - o .bss (mbss_<nome>) é zerado.
// Visto no PCSX2 em 21/11/2026: o menu ('sel') fecha e reabre ao sair do título.
// Ler do ELF não gasta RAM; guardar uma cópia de todos os .data custaria ~6,6 MB.
#include <psyz/log.h>
#include <psyz/module.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ps2_modulos.h"

#define MAX_ABERTOS 16
#define MAX_MODULOS 256
static const Ps2Modulo* abertos[MAX_ABERTOS];
static unsigned char ja_aberto[MAX_MODULOS]; // índice na tabela -> já rodou
char g_Ps2CaminhoElf[256];                   // preenchido pelo ps2_main.c

static void LogTamanhos(void) {
    static int feito;
    unsigned dados = 0, bss = 0;
    if (feito) {
        return;
    }
    feito = 1;
    for (int i = 0; i < g_Ps2ModulosQtd; i++) {
        const Ps2Modulo* m = &g_Ps2Modulos[i];
        dados += (unsigned)(m->dados_fim - m->dados_ini);
        bss += (unsigned)(m->bss_fim - m->bss_ini);
    }
    INFOF("ps2: %d overlays no ELF, .data somado %u KB, .bss somado %u KB",
          g_Ps2ModulosQtd, dados / 1024, bss / 1024);
}

static uint32_t Le32(const unsigned char* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Relê [ini, fim) do arquivo ELF: acha o segmento PT_LOAD que contém o
// endereço e converte para posição no arquivo (p_offset + endereço - p_vaddr).
static int RelerDoElf(char* ini, char* fim) {
    unsigned char cab[52], ph[32];
    uint32_t end = (uint32_t)(uintptr_t)ini, tam = (uint32_t)(fim - ini);
    int ok = -1;
    if (tam == 0) {
        return 0;
    }
    FILE* f = fopen(g_Ps2CaminhoElf, "rb");
    if (!f) {
        ERRORF("não abriu o ELF '%s' para reler o overlay", g_Ps2CaminhoElf);
        return -1;
    }
    if (fread(cab, 1, sizeof(cab), f) == sizeof(cab) && !memcmp(cab, "\177ELF", 4)) {
        uint32_t phoff = Le32(cab + 0x1C);
        unsigned phent = cab[0x2A] | (cab[0x2B] << 8);
        unsigned phnum = cab[0x2C] | (cab[0x2D] << 8);
        DEBUGF("ELF: phoff=%u phent=%u phnum=%u faixa %08X+%u", (unsigned)phoff,
               phent, phnum, (unsigned)end, (unsigned)tam);
        for (unsigned i = 0; i < phnum; i++) {
            if (fseek(f, (long)(phoff + i * phent), SEEK_SET) != 0 ||
                fread(ph, 1, sizeof(ph), f) != sizeof(ph)) {
                break;
            }
            uint32_t tipo = Le32(ph), off = Le32(ph + 4), vaddr = Le32(ph + 8);
            uint32_t filesz = Le32(ph + 16);
            DEBUGF("ELF: ph%u tipo=%u off=%08X vaddr=%08X filesz=%08X", i,
                   (unsigned)tipo, (unsigned)off, (unsigned)vaddr, (unsigned)filesz);
            if (tipo != 1 || end < vaddr || end + tam > vaddr + filesz) {
                continue; // não é PT_LOAD ou não contém a faixa inteira
            }
            if (fseek(f, (long)(off + (end - vaddr)), SEEK_SET) == 0 &&
                fread(ini, 1, tam, f) == tam) {
                ok = 0;
            }
            break;
        }
    }
    fclose(f);
    if (ok != 0) {
        ERRORF("não achou %u bytes em %08X no ELF", (unsigned)tam, (unsigned)end);
    }
    return ok;
}

PsyzModule Psyz_ModuleOpen(const char* name, void* param) {
    LogTamanhos();
    for (int i = 0; name && i < g_Ps2ModulosQtd; i++) {
        const Ps2Modulo* m = &g_Ps2Modulos[i];
        if (strcmp(m->nome, name) != 0) {
            continue;
        }
        for (int d = 0; d < MAX_ABERTOS; d++) {
            if (abertos[d]) {
                continue;
            }
            unsigned dados = (unsigned)(m->dados_fim - m->dados_ini);
            unsigned bss = (unsigned)(m->bss_fim - m->bss_ini);
            if (i < MAX_MODULOS && ja_aberto[i]) {
                int r = RelerDoElf(m->dados_ini, m->dados_fim);
                memset(m->bss_ini, 0, bss);
                INFOF("ps2: overlay '%s' reaberto: .data relido do ELF (%u B, %s), "
                      ".bss zerado (%u B)", m->nome, dados, r ? "FALHOU" : "ok", bss);
            } else {
                INFOF("ps2: overlay '%s' (.data %u B, .bss %u B)", m->nome, dados, bss);
            }
            if (i < MAX_MODULOS) {
                ja_aberto[i] = 1;
            }
            abertos[d] = m;
            m->start(param);
            return (PsyzModule)(d + 1);
        }
        ERRORF("muitos overlays abertos ao mesmo tempo");
        return 0;
    }
    ERRORF("overlay '%s' não está no ELF", name ? name : "(nulo)");
    return 0;
}

void Psyz_ModuleClose(PsyzModule module) {
    if (module == 0 || module > MAX_ABERTOS || !abertos[module - 1]) {
        WARNF("overlay %u inválido ou já fechado", module);
        return;
    }
    abertos[module - 1]->stop();
    abertos[module - 1] = NULL;
}
