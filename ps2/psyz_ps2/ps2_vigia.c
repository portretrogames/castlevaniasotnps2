// SPDX-License-Identifier: MIT
// Vigia do sotn_log.elf: uma thread de prioridade alta, acordada pelo VBlank a
// cada ~1 s, que anota num arquivo à parte (sotn_vigia_V<n>.txt) onde cada
// thread está: o passo do boot (g_Ps2Passo), quadros mostrados, leituras do
// pendrive e o estado das threads do jogo, do som e da música (rodando,
// esperando semáforo, dormindo). Feito para a tela preta no pendrive (V30/V31):
// o log normal só vai ao pendrive de ~10 em ~10 s e um travamento antes disso
// não deixava rastro.
//
// Arquivo próprio, com open/write/close direto (sem o FILE do newlib nem o
// buffer do kit/diagnostico, que não são reentrantes). O fileXio serializa as
// chamadas das várias threads. Só existe no ELF de log; para depois de
// VIGIA_LINHAS linhas gravadas (as linhas só vão ao pendrive em Laco, quando
// os quadros param). Só acorda depois que a tela instala o VBlank: os passos
// antes disso (pendrive, .cue, índice) ficam no log normal (Ps2_LogAgora).
#include <fcntl.h>
#include <kernel.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "ps2_interno.h"

const char* volatile g_Ps2Passo = "início";
const char* volatile g_Ps2PassoSom = "-";
const char* volatile g_Ps2PassoXa = "-";
volatile unsigned g_Ps2SomVoltas;
volatile int g_Ps2VigiaThread = -1;

#ifdef PS2_LOG
#define VIGIA_LINHAS 3600 // ~1 h de travamento a 1 linha/s

static char caminho[PS2_CAMINHO_MAX];
// estado do jogo (include/game.h: enums e u32, todos de 4 bytes)
extern int g_GameState, g_IsMoviePlaying, g_StageId;
extern unsigned g_GameStep, g_GameEngineStep, g_CdStep;
static int principal = -1;
static unsigned char pilha[16 * 1024] __attribute__((aligned(16)));
extern void* _gp;

// "R" rodando, "P" pronta, "S<id>" esperando o semáforo id, "D" dormindo,
// "Z" suspensa; "-" sem thread
static void Estado(int id, char* s, size_t n) {
    ee_thread_status_t st;
    if (id < 0) {
        snprintf(s, n, "-");
        return;
    }
    memset(&st, 0, sizeof(st));
    if (ReferThreadStatus(id, &st) < 0) {
        snprintf(s, n, "?");
        return;
    }
    if (st.status & THS_RUN) {
        snprintf(s, n, "R");
    } else if (st.status & THS_READY) {
        snprintf(s, n, "P");
    } else if (st.status & THS_WAIT) {
        if (st.waitType == 2) { // 1 = SleepThread, 2 = WaitSema (kernel do EE)
            snprintf(s, n, "S%d", st.waitId);
        } else {
            snprintf(s, n, "D");
        }
    } else if (st.status & THS_SUSPEND) {
        snprintf(s, n, "Z");
    } else {
        snprintf(s, n, "x%x", st.status);
    }
}

// Linhas que ainda não foram ao pendrive (as últimas VIGIA_FILA). Gravar a
// cada 1 s travava o jogo (o fileXio é um só para o disco, a música e o log):
// agora só grava quando os quadros param (travamento, ou tela de carga), com
// exceção, ou no começo (VIGIA_INICIO linhas, para a tela preta do boot).
#define VIGIA_FILA 20
#define VIGIA_INICIO 30
static char fila[VIGIA_FILA][640];
static unsigned fila_tam[VIGIA_FILA], fila_n, fila_ini;

static void Guardar(const char* s, size_t tam) {
    unsigned i = (fila_ini + fila_n) % VIGIA_FILA;
    if (fila_n == VIGIA_FILA) { // cheia: perde a mais velha
        fila_ini = (fila_ini + 1) % VIGIA_FILA;
    } else {
        fila_n++;
    }
    memcpy(fila[i], s, tam);
    fila_tam[i] = tam;
}

// tudo o que está na fila, numa abertura só; devolve quantas linhas gravou
static unsigned Despejar(void) {
    unsigned n = fila_n;
    if (!n) {
        return 0;
    }
    int fd = open(caminho, O_WRONLY | O_APPEND | O_CREAT, 0666);
    if (fd < 0) {
        return 0; // pendrive ocupado/fora: as linhas ficam para a próxima vez
    }
    for (; fila_n; fila_n--, fila_ini = (fila_ini + 1) % VIGIA_FILA) {
        if (write(fd, fila[fila_ini], fila_tam[fila_ini]) != (int)fila_tam[fila_ini]) {
            break; // pendrive cheio/erro: o resto fica na fila (revisão)
        }
    }
    close(fd);
    return n - fila_n;
}

static void Laco(void* arg) {
    (void)arg;
    char linha[640], jogo[12], som[12], xa[12], tela[192], ex[96];
    unsigned quadros_antes = 0, vb_antes = 0, gravadas = 0;
    for (unsigned k = 0; gravadas < VIGIA_LINHAS; k++) {
        SleepThread();
        Estado(principal, jogo, sizeof(jogo));
        Estado(g_Ps2SomThread, som, sizeof(som));
        Estado(Ps2Xa_Thread(), xa, sizeof(xa));
        unsigned lidos = 0, faltas = 0;
        Ps2Xa_Estatisticas(&lidos, &faltas);
        Ps2Gpu_Tela(tela, sizeof(tela));
        Ps2Excecao_Texto(ex, sizeof(ex));
        int n = snprintf(linha, sizeof(linha),
                         "vb=%u q=%u iso=%u xa=%u/%u est=%d/%u/%u filme=%d cd=%u area=%d | "
                         "%s | jogo %s [%s] | som %s [%s] %u | xa %s [%s] | ex %s\n",
                         Ps2Tela_VBlanks(), g_Ps2QuadrosTotal, Ps2Iso_Leituras(), lidos, faltas,
                         g_GameState, g_GameStep, g_GameEngineStep, g_IsMoviePlaying, g_CdStep,
                         g_StageId, tela, jogo, g_Ps2Passo, som, g_Ps2PassoSom,
                         g_Ps2SomVoltas, xa, g_Ps2PassoXa, ex);
        if (n <= 0) {
            continue;
        }
        size_t tam = (size_t)n;
        if (tam >= sizeof(linha)) { // cortada: a linha ainda termina em \n
            tam = sizeof(linha) - 1;
            linha[tam - 1] = '\n';
        }
        Guardar(linha, tam);
        // quadros parados há ~1 s (travou, ou tela de carga), exceção, ou o
        // começo: vai ao pendrive com as linhas de antes (o que levou até ali)
        // "parados" conta só com ~0,5 s de VBlank desde a última olhada: uma
        // gravação demorada deixa acordadas pendentes (o iWakeupThread conta) e
        // a volta seguinte vem logo, ainda sem quadro novo (revisão)
        unsigned q = g_Ps2QuadrosTotal, vb = Ps2Tela_VBlanks();
        int parados = q == quadros_antes && vb - vb_antes >= 30u;
        if (k < VIGIA_INICIO || parados || ex[0] != '-' || ex[1] != 0) {
            gravadas += Despejar();
            // a referência é o fim da gravação, não o começo: o tempo dela
            // não conta para a próxima olhada (revisão)
            q = g_Ps2QuadrosTotal;
            vb = Ps2Tela_VBlanks();
        }
        quadros_antes = q;
        vb_antes = vb;
    }
    g_Ps2VigiaThread = -1;
    ExitDeleteThread();
}

void Ps2Vigia_Iniciar(const char* arquivo) {
    if (g_Ps2VigiaThread >= 0 || strlen(arquivo) >= sizeof(caminho)) {
        return;
    }
    strcpy(caminho, arquivo);
    int fd = open(caminho, O_WRONLY | O_CREAT | O_TRUNC, 0666); // um arquivo por execução
    if (fd < 0) {
        printf("ps2: vigia: não criei %s\n", caminho);
        return;
    }
    close(fd);
    principal = GetThreadId();
    ee_thread_t t;
    memset(&t, 0, sizeof(t));
    t.func = (void*)Laco;
    t.stack = pilha;
    t.stack_size = sizeof(pilha);
    t.gp_reg = &_gp;
    t.initial_priority = 10; // acima do som (24) e da música: roda mesmo com o jogo preso num laço
    int id = CreateThread(&t);
    if (id < 0 || StartThread(id, NULL) < 0) {
        printf("ps2: vigia não criada (%d)\n", id);
        if (id >= 0) {
            DeleteThread(id);
        }
        return;
    }
    g_Ps2VigiaThread = id;
    printf("ps2: vigia gravando em %s\n", caminho);
}
#else
void Ps2Vigia_Iniciar(const char* arquivo) { (void)arquivo; }
#endif
