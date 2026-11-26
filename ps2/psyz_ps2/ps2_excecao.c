// SPDX-License-Identifier: MIT
// Exceção do EE no sotn_log.elf: no console uma exceção (Address Error, Bus
// Error, instrução reservada, trap...) só congelava tudo, sem rastro. Aqui um
// tratador do libeedebug guarda a causa, o EPC, o BadVAddr, o RA e o SP e
// desvia a thread que falhou para PosExcecao, que grava isso no log e dorme
// (as outras threads seguem). O EPC vira linha de código com
//   mips64r5900el-ps2-elf-addr2line -f -e sotn_log.elf <epc>
// Só existe no ELF de log.
#include <ee_debug.h>
#include <kernel.h>
#include <stdint.h>
#include <stdio.h>
#include "kit/diagnostico.h"
#include "ps2_interno.h"

#ifdef PS2_LOG
static volatile u32 ex_cause, ex_epc, ex_bad, ex_ra, ex_sp;
static volatile int ex_vezes, ex_thread;

// Para a vigia (ps2_vigia.c) gravar em toda linha: o log normal pode não
// chegar ao pendrive depois da exceção, a vigia segue gravando.
void Ps2Excecao_Texto(char* s, unsigned n) {
    if (!ex_vezes) {
        snprintf(s, n, "-");
        return;
    }
    snprintf(s, n, "excode=%u epc=%08X bad=%08X ra=%08X sp=%08X th=%d n=%d",
             (unsigned)((ex_cause >> 2) & 0x1F), (unsigned)ex_epc, (unsigned)ex_bad,
             (unsigned)ex_ra, (unsigned)ex_sp, ex_thread, ex_vezes);
}

static void PosExcecao(void) {
    int th = GetThreadId();
    // a thread acompanha os registradores da primeira exceção (o Tratador só
    // guarda a primeira); uma segunda, em outra thread, não a troca
    if (ex_thread < 0)
        ex_thread = th;
    printf("ps2: EXCECAO excode=%u cause=%08X epc=%08X badvaddr=%08X ra=%08X "
           "sp=%08X thread=%d passo=%s\n",
           (unsigned)((ex_cause >> 2) & 0x1F), (unsigned)ex_cause, (unsigned)ex_epc,
           (unsigned)ex_bad, (unsigned)ex_ra, (unsigned)ex_sp, th, g_Ps2Passo);
    kit_log_gravar();
    for (;;) {
        SleepThread();
    }
}

static int Tratador(EE_RegFrame* f) {
    // só a primeira (se o próprio PosExcecao falhar, não sobrescreve)
    if (ex_vezes++ == 0) {
        ex_cause = f->cause;
        ex_epc = f->epc;
        ex_bad = f->badvaddr;
        ex_ra = f->ra[0];
        ex_sp = f->sp[0];
        ex_thread = -1; // a thread é conhecida em PosExcecao
    }
    f->epc = (u32)(uintptr_t)PosExcecao; // volta (eret) já em PosExcecao
    return 0;
}

void Ps2Excecao_Instalar(void) {
    // causas do nível 1 que o libeedebug desvia: TLB (1-3), Address/Bus Error
    // (4-7), instrução reservada, coprocessador, overflow, trap (10-13)
    static const int causas[] = {1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 13};
    if (ee_dbg_install(1) < 0) {
        printf("ps2: tratador de exceção não instalado\n");
        return;
    }
    for (unsigned i = 0; i < sizeof(causas) / sizeof(causas[0]); i++) {
        ee_dbg_set_level1_handler(causas[i], Tratador);
    }
    printf("ps2: tratador de exceção instalado\n");
}
#else
void Ps2Excecao_Instalar(void) {}
void Ps2Excecao_Texto(char* s, unsigned n) { snprintf(s, n, "-"); }
#endif
