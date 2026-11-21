// SPDX-License-Identifier: MIT
// Backend PS2 do PsyZ, etapa 2: log, som sem saída, controle e o resto.
#include <psyz.h>
#include <psyz/audio.h>
#include <psyz/input.h>
#include <psyz/log.h>
#include <psyz/spu.h>
#include <libetc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ps2_interno.h"

// ---- log -------------------------------------------------------------------
// printf do EE: aparece no console do PCSX2 e no PS2Link. O arquivo de log no
// pendrive (kit/diagnostico) entra na etapa 4.
void psyz_log(unsigned int level, const char* file, unsigned int line,
              const char* func, const char* fmt, ...) {
    static const char niveis[] = "DIWE";
    va_list args;
    if (level >= sizeof(niveis) - 1) {
        return;
    }
    // uma linha inteira por chamada: cada printf no PS2 é uma ida ao IOP
    char linha[512];
    int n = snprintf(linha, sizeof(linha), "[%c][%s:%u][%s] ", niveis[level],
                     file, line, func);
    if (n < 0) {
        n = 0;
    } else if (n >= (int)sizeof(linha) - 2) {
        n = (int)sizeof(linha) - 2;
    }
    va_start(args, fmt);
    int m = vsnprintf(linha + n, sizeof(linha) - n - 1, fmt, args);
    va_end(args);
    if (m < 0) {
        m = 0;
    }
    n += m;
    if (n > (int)sizeof(linha) - 2) {
        n = (int)sizeof(linha) - 2;
    }
    linha[n++] = '\n';
    linha[n] = '\0';
    fputs(linha, stdout);
}

// ---- som -------------------------------------------------------------------
// A SPU do PS1 roda em software (psyz_spu.c) para o jogo poder gravar e ler a
// memória de som e os registradores; ninguém puxa as amostras ainda, então o
// custo é quase zero. A saída pelo audsrv (kit/som.h) entra na etapa 5.
int Psyz_AudioInit(void) {
    static int iniciado;
    if (!iniciado) {
        Psyz_SpuInit();
        iniciado = 1;
        INFOF("ps2: som sem saída (etapa 2)");
    }
    return 0;
}
void Psyz_AudioDestroy(void) {}
void Psyz_AudioPause(void) {}
void Psyz_AudioUnpause(void) {}
void Psyz_AudioLock(void) {}   // sem thread de áudio: nada a travar
void Psyz_AudioUnlock(void) {}

// ---- controle --------------------------------------------------------------
// Etapa 2: sem libpad. Com PS2_AUTO_START o "controle" aperta START por 6
// quadros a cada 3 s, para o teste no PCSX2 passar das telas que esperam botão.

void MyPadInit(int mode) { (void)mode; }

void Psyz_PadsPoll(void) {
    char frame[PSYZ_PAD_BUF_LEN];
    u_long apertado = 0;
#ifdef PS2_AUTO_START
    if (g_Ps2QuadrosTotal > 120 && (g_Ps2QuadrosTotal % 180) < 6) {
        apertado |= PADstart;
    }
#endif
    // formato do PsyZ (sdl3_common.h BuildPadFrame): byte 2 = parte alta
    // (direcional, Start/Select), byte 3 = parte baixa; ativo em 0
    memset(frame, 0, sizeof(frame));
    frame[0] = 0x00;
    frame[1] = (char)PSYZ_CTRL_DIGITAL_PAD;
    frame[2] = (char)(~(apertado >> 8) & 0xFF);
    frame[3] = (char)(~apertado & 0xFF);
    Psyz_PadsSet(0, frame, sizeof(frame));
    memset(frame, 0xFF, sizeof(frame)); // porta 2 desligada
    Psyz_PadsSet(1, frame, sizeof(frame));
}

// ---- diversos ----------------------------------------------------------------
void Psyz_SetTitle(const char* str) { (void)str; }
void Psyz_SetWindowScale(int scale) { (void)scale; }
int Psyz_QuitRequested(void) { return 0; }
int Psyz_DebugServer(int port) {
    (void)port;
    return -1;
}
void Psyz_DebugServerStop(void) {}
void ResetPlatform(void) {} // chamado por ResetGame (src/pc/sotn.c) ao sair
