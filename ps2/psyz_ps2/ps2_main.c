// SPDX-License-Identifier: MIT
// main() do port no PS2 (no PC o main fica em src/pc/main.c, que no PS2 sai
// com #ifndef __PS2__). Compilado junto com ps2_os.c (includes do ps2sdk).
//
// Estrutura esperada na pasta do ELF (host: no PCSX2/PS2Link, mass: no pendrive):
//   sotn.elf (e sotn_log.elf)
//   disks/sotn.us.cue + sotn.us.bin + "sotn.us (Track 2).bin"  (o PsyZ lê o CD)
//   disks/us/...   arquivos do disco (src/pc abre "disks/us/DRA.BIN" e
//                  SOTN_DATA_DIR "/BIN/..." com SOTN_DATA_DIR = "disks/us")
//
// Ordem no console (igual ao port do Tekken, kit/): reinicia o IOP e carrega os
// módulos USB embutidos (kit_arm_preparar), espera o pendrive montar, abre o
// log (só no sotn_log.elf), liga o controle. No PCSX2 (host:) o IOP fica como
// está. Depois muda a pasta atual para a do ELF: o jogo abre caminhos relativos.
#include <kernel.h>
#include <sifrpc.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "kit/armazenamento.h"
#include "kit/controle.h"
#include "kit/diagnostico.h"
#include "ps2_interno.h"

int Main(int argc, char* argv[]); // src/pc/main.c

#define DISCO "disks/sotn.us.cue"

// pasta do ELF sem a barra final: "mass:/APPS/SOTN/" -> "mass:/APPS/SOTN",
// "host:" fica "host:" (chdir quer o dispositivo com os dois pontos)
static void SemBarraFinal(char* p) {
    size_t n = strlen(p);
    if (n > 1 && p[n - 1] == '/' && p[n - 2] != ':') {
        p[n - 1] = '\0';
    }
}

int main(int argc, char* argv[]) {
    static char pasta[256], caminho[300];
    const char* elf = argc > 0 && argv[0] ? argv[0] : "host:sotn.elf";
    SifInitRpc(0);
    printf("ps2: Castlevania SOTN port (Retrogames), compilado em %s %s\n",
           __DATE__, __TIME__);

    int tem_pasta = kit_arm_pasta_do_elf(elf, pasta, sizeof(pasta));
    if (!tem_pasta) {
        strcpy(pasta, "host:");
    }
#ifdef PS2_FORCAR_IOP
    const int forcar = 1; // FORCAR_IOP=1: caminho do console (IOP + USB) no PCSX2
#else
    const int forcar = 0;
#endif
    int arm = kit_arm_preparar(elf, forcar);
    int achou = 0;
    if (arm == KIT_ARM_OK) {
        // O pendrive leva alguns segundos para montar. Se o carregador não
        // passou a pasta no argv[0] (ou passou host: com FORCAR_IOP), tenta
        // também a pasta padrão do OPL no USB.
        static char c0[300], c1[300], c2[300], achado[300];
        snprintf(c0, sizeof(c0), "%s%s", pasta, DISCO);
        snprintf(c1, sizeof(c1), "mass:/APPS/SOTN/%s", DISCO);
        snprintf(c2, sizeof(c2), "mass:APPS/SOTN/%s", DISCO);
        const char* const lista[] = {c0, c1, c2, NULL};
        achou = kit_arm_esperar(lista, 10000u, achado, sizeof(achado)) == KIT_ARM_OK;
        if (achou && strcmp(achado, c0) != 0) {
            // usa a pasta onde o disco apareceu ("...APPS/SOTN/")
            size_t n = strlen(achado) - strlen(DISCO);
            if (n < sizeof(pasta)) {
                memcpy(pasta, achado, n);
                pasta[n] = '\0';
            }
        }
    }
#ifdef PS2_LOG
    if (arm == KIT_ARM_OK) {
        snprintf(caminho, sizeof(caminho), "%ssotn_log.txt", pasta);
        if (kit_log_iniciar(caminho)) {
            printf("ps2: log em %s, compilado em %s %s\n", caminho, __DATE__, __TIME__);
            fputs(kit_arm_mensagens(), stdout);
        }
    }
#endif
    // depois do log aberto: no console o que sai antes dele não fica em lugar nenhum
    printf("ps2: ELF em '%s', pasta '%s', armazenamento %d (%s)\n", elf, pasta, arm,
           arm == KIT_ARM_OK ? "USB" : arm == KIT_ARM_HOST ? "host" : "ERRO");
    if (arm == KIT_ARM_OK && !achou) {
        printf("ps2: ERRO: não achei %s%s (copie a pasta disks/ ao lado do ELF)\n",
               pasta, DISCO);
    }
#ifdef PS2_LOG
    kit_log_gravar(); // o arquivo já fica com tamanho > 0
#else
    // sem log no console: cada printf iria ao IOP sem ninguém ler
    if (arm == KIT_ARM_OK) {
        kit_log_silenciar();
    }
#endif
    printf("ps2: controle: %d porta(s)\n", kit_controle_iniciar(2));

    // pasta atual = pasta do ELF (o jogo abre "disks/..." relativo)
    SemBarraFinal(pasta);
    int mudou = chdir(pasta) == 0;
    printf("ps2: chdir('%s') %s\n", pasta, mudou ? "ok" : "FALHOU");
    // Caminho do ELF para reler os overlays: com dispositivo ("host:", "mass:")
    // ou absoluto vale de qualquer pasta; relativo, depois do chdir só o nome.
    const char* guardar = elf;
    if (mudou && !strchr(elf, ':') && elf[0] != '/') {
        const char* barra = strrchr(elf, '/');
        guardar = barra ? barra + 1 : elf;
    }
    if (strlen(guardar) >= sizeof(g_Ps2CaminhoElf)) {
        printf("ps2: caminho do ELF longo demais, overlays não serão relidos\n");
    } else {
        strcpy(g_Ps2CaminhoElf, guardar);
    }

    // argumentos do jogo (src/pc/main.c): o disco sempre; o resto, se vier
    static char* args[16];
    int n = 0;
    args[n++] = "sotn";
    args[n++] = "--disk";
    args[n++] = DISCO;
#ifdef PS2_ESTAGIO
    // teste: entra direto numa área (opção --stage da versão PC), ex. nz0
    args[n++] = "--stage";
    args[n++] = PS2_ESTAGIO;
#endif
    for (int i = 1; i < argc && n < 15; i++) {
        args[n++] = argv[i];
    }
    args[n] = NULL;
    int r = Main(n, args);
    printf("ps2: Main terminou com %d\n", r);
#ifdef PS2_LOG
    kit_log_gravar();
#endif
    SleepThread();
    return r;
}
