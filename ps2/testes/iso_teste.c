// Teste no PC do ps2_iso.c: cada arquivo da pasta extraída (disks/us, feita
// pelo sotn-disk) tem que sair igual, byte a byte, lido de dentro do .bin.
// Uso: bash ps2/testes/iso_teste.sh
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// funopen (BSD/newlib) por cima do fopencookie (glibc), só para o teste
static int (*g_ler)(void*, char*, int);
static long (*g_pos)(void*, long, int);
static int (*g_fechar)(void*);
static ssize_t Ler(void* c, char* b, size_t n) { return g_ler(c, b, (int)n); }
static int Pos(void* c, off64_t* o, int w) {
    long r = g_pos(c, (long)*o, w);
    if (r < 0) return -1;
    *o = r;
    return 0;
}
static int Fechar(void* c) { return g_fechar(c); }
static FILE* funopen_teste(void* c, int (*l)(void*, char*, int), void* e,
                           long (*p)(void*, long, int), int (*f)(void*)) {
    (void)e;
    g_ler = l; g_pos = p; g_fechar = f;
    cookie_io_functions_t io = {Ler, NULL, Pos, Fechar};
    return fopencookie(c, "r", io);
}
void Ps2_LogAgora(void) {}
const char* volatile g_Ps2Passo; // ps2_vigia.c (só no ELF de log)
// ps2_main.c: caminho dentro da ISO do criador; no PC o caminho fica como está
// (faltava aqui desde que o ps2_iso.c passou a chamá-lo: o teste não ligava)
int Ps2_CaminhoCd(char* caminho, size_t tam) { (void)caminho; (void)tam; return 1; }
#define funopen funopen_teste
#define fpos_t long
#include "../../kit/psyz/ps2_iso.c" // kit 0.34.0 (antes ps2/psyz_ps2)

int main(int argc, char** argv) {
    if (argc < 3 || !Ps2Iso_Montar(argv[1])) {
        return 2;
    }
    char lin[1024], ext[2048];
    int ok = 0, erro = 0;
    while (fgets(lin, sizeof(lin), stdin)) {
        lin[strcspn(lin, "\n")] = 0;
        if (!lin[0]) continue;
        snprintf(ext, sizeof(ext), "%s/%s", argv[2], lin);
        FILE* a = fopen(ext, "rb");
        FILE* b = Ps2Iso_Abrir(lin);
        if (!a || !b) {
            printf("FALTA %s (%s)\n", lin, !b ? "no .bin" : "extraído");
            erro++;
            if (a) fclose(a);
            if (b) fclose(b);
            continue;
        }
        fseek(a, 0, SEEK_END); fseek(b, 0, SEEK_END);
        long ta = ftell(a), tb = ftell(b);
        fseek(a, 0, SEEK_SET); fseek(b, 0, SEEK_SET);
        int igual = ta == tb;
        static char ba[1 << 16], bb[1 << 16];
        while (igual) {
            size_t na = fread(ba, 1, sizeof(ba), a), nb = fread(bb, 1, sizeof(bb), b);
            if (na != nb || memcmp(ba, bb, na)) igual = 0;
            if (!na) break;
        }
        // e um pedaço no meio, com fseek (FileReadToBuf usa deslocamento)
        if (igual && ta > 5000) {
            fseek(a, ta / 3 + 7, SEEK_SET); fseek(b, ta / 3 + 7, SEEK_SET);
            size_t na = fread(ba, 1, 3000, a), nb = fread(bb, 1, 3000, b);
            igual = na == nb && !memcmp(ba, bb, na);
        }
        if (igual) ok++;
        else { printf("DIFERENTE %s (%ld x %ld bytes)\n", lin, ta, tb); erro++; }
        fclose(a); fclose(b);
    }
    printf("%d iguais, %d com problema; %u leituras do .bin\n", ok, erro, Ps2Iso_Leituras());
    return erro != 0 || ok == 0; // nenhuma comparação também é falha
}
