// SPDX-License-Identifier: MIT
// main() do port no PS2 (no PC o main fica em src/pc/main.c, que no PS2 sai
// com #ifndef __PS2__). Compilado junto com ps2_os.c (includes do ps2sdk).
//
// Estrutura esperada na pasta do ELF (host: no PCSX2/PS2Link, mass: no pendrive):
//   sotn.elf
//   data/...            arquivos do disco (o jogo abre SOTN_DATA_DIR "/BIN/...")
//   disks/sotn.us.cue   + sotn.us.bin e a faixa 2 (o PsyZ lê o CD por aqui)
//   disks/us/DRA.BIN    (src/pc/sotn.c abre esse caminho relativo)
#include <kernel.h>
#include <sifrpc.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int Main(int argc, char* argv[]); // src/pc/main.c
extern char g_Ps2CaminhoElf[256]; // ps2_modulos.c: reler overlays do ELF

// pasta do ELF a partir do argv[0]: "host:/x/sotn.elf" -> "host:/x"
static void PastaDoElf(const char* elf, char* pasta, size_t tam) {
    const char* barra = strrchr(elf, '/');
    const char* dois = strchr(elf, ':');
    size_t n;
    if (barra) {
        n = (size_t)(barra - elf);
    } else if (dois) {
        n = (size_t)(dois - elf) + 1; // "host:sotn.elf" -> "host:"
    } else {
        n = 0;
    }
    if (n >= tam) {
        n = tam - 1;
    }
    memcpy(pasta, elf, n);
    pasta[n] = '\0';
}

int main(int argc, char* argv[]) {
    static char pasta[256];
    SifInitRpc(0);
    const char* elf = argc > 0 && argv[0] ? argv[0] : "host:sotn.elf";
    strncpy(g_Ps2CaminhoElf, elf, sizeof(g_Ps2CaminhoElf) - 1);
    PastaDoElf(elf, pasta, sizeof(pasta));
    printf("ps2: Castlevania SOTN port (Retrogames), etapa 2 (sem tela)\n");
    printf("ps2: ELF em '%s', pasta '%s'\n", argc > 0 ? argv[0] : "?", pasta);
    if (pasta[0] && chdir(pasta) != 0) {
        printf("ps2: chdir('%s') falhou\n", pasta);
    }
    // argumentos do jogo (src/pc/main.c): o disco sempre; o resto, se vier
    static char* args[16];
    int n = 0;
    args[n++] = "sotn";
    args[n++] = "--disk";
    args[n++] = "disks/sotn.us.cue";
    for (int i = 1; i < argc && n < 15; i++) {
        args[n++] = argv[i];
    }
    args[n] = NULL;
    int r = Main(n, args);
    printf("ps2: Main terminou com %d\n", r);
    SleepThread();
    return r;
}
