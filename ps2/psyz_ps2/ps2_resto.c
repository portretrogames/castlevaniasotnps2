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
#include "kit/controle.h"
#include "kit/diagnostico.h"
#include "ps2_interno.h"

// ---- log -------------------------------------------------------------------
// printf do EE: aparece no console do PCSX2 e no PS2Link; no sotn_log.elf vai
// para o buffer do kit/diagnostico e para sotn_log.txt no pendrive. Linha de
// ERRO grava na hora: se o jogo travar logo depois, ela já está no arquivo.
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
#ifdef PS2_LOG
    // erro grava na hora, mas no máximo a cada ~0,5 s: cada gravação trava
    // ~50 ms, e um erro que se repete todo quadro congelaria o jogo
    // (um erro que ficou só no buffer sai na gravação periódica de ~10 s)
    if (level == LOG_LEVEL_E) {
        static int ja_gravou;
        static uint32_t ultimo;
        if (!ja_gravou || kit_ms_desde(ultimo) >= 500u) {
            kit_log_gravar();
            ultimo = kit_relogio();
            ja_gravou = 1;
        }
    }
#endif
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
// Controle do PS2 pelo kit (libpad, portas 1 e 2). Os botões do kit já vêm na
// ordem do protocolo do PS1 e ativos em 0: byte baixo = Select, L3, R3, Start,
// direcional; byte alto = L2, R2, L1, R1, triângulo, círculo, X, quadrado.
// Com PS2_AUTO_START, além disso, START por 6 quadros a cada 3 s (teste no
// PCSX2 sem controle, para passar das telas que esperam botão).

void MyPadInit(int mode) { (void)mode; }

void Psyz_PadsPoll(void) {
    char frame[PSYZ_PAD_BUF_LEN];
    for (int porta = 0; porta < 2; porta++) {
        kit_controle_estado e;
        kit_controle_ler(porta, &e);
        uint16_t b = e.conectado ? e.botoes : 0xFFFFu; // ativo em 0
#ifdef PS2_AUTO_START
        if (porta == 0 && g_Ps2QuadrosTotal > 120 && (g_Ps2QuadrosTotal % 180) < 6) {
            b &= (uint16_t)~KIT_BOTAO_START;
            e.conectado = 1;
        }
#endif
        if (!e.conectado) {
            memset(frame, 0xFF, sizeof(frame)); // porta sem controle
        } else {
            // formato do PsyZ (sdl3_common.h BuildPadFrame): byte 2 =
            // Select..Esquerda, byte 3 = L2..Quadrado, ativos em 0
            memset(frame, 0, sizeof(frame));
            frame[0] = 0x00;
            frame[1] = (char)PSYZ_CTRL_DIGITAL_PAD;
            frame[2] = (char)(b & 0xFF);
            frame[3] = (char)(b >> 8);
        }
        Psyz_PadsSet(porta, frame, sizeof(frame));
    }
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
