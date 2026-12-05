// SPDX-License-Identifier: MIT
// Trapaças GameShark (kit/trapacas.h, 0.14.0) no SOTN nativo: o código do PS1
// ("80097BA0 270F") vira escrita na variável do port pela tabela gerada no
// build (ps2_trapacas_mapa.h). A lista abre no jogo com L2+R2+SELECT (o jogo
// para); X liga/desliga, O ou START volta.
//
// De onde vêm: TRAPACAS.TXT na pasta do ELF (pendrive) ou na raiz da ISO; sem
// ele, a lista padrão abaixo (feita da struct PlayerStatus do sotn-decomp,
// include/game.h, que anota o endereço do PS1 de cada campo). As ligadas ficam
// em TRAPACAS.LIG ao lado (só no pendrive: a ISO não se grava).
// Compilado no alvo psyz_ps2_os (includes do ps2sdk).
#include <stdio.h>
#include <string.h>
#include "kit/controle.h"
#include "kit/trapacas.h"
#include "ps2_interno.h"
#include "ps2_trapacas_mapa.h"

// Lista padrão (Castlevania SOTN USA, g_Status em 0x80097964). Valores
// 32 bits em dois códigos de 16 (parte baixa, parte alta = 0).
static const char kPadrao[] =
    "# Trapacas do Castlevania SOTN (USA), codigos GameShark do PS1.\n"
    "# L2+R2+SELECT no jogo abre a lista. Este arquivo pode ser trocado: TRAPACAS.TXT na pasta do jogo.\n"
    "Vida 9999 = 80097BA0 270F + 80097BA2 0000 + 80097BA4 270F + 80097BA6 0000\n"
    "MP 999 = 80097BB0 03E7 + 80097BB2 0000 + 80097BB4 03E7 + 80097BB6 0000\n"
    "Coracoes 999 = 80097BA8 03E7 + 80097BAA 0000 + 80097BAC 03E7 + 80097BAE 0000\n"
    "Ouro 999999 = 80097BF0 423F + 80097BF2 000F\n"
    "Experiencia maxima = 80097BEC 967F + 80097BEE 0098\n"
    "Forca 99 = 80097BB8 0063 + 80097BBA 0000\n"
    "Constituicao 99 = 80097BBC 0063 + 80097BBE 0000\n"
    "Inteligencia 99 = 80097BC0 0063 + 80097BC2 0000\n"
    "Sorte 99 = 80097BC4 0063 + 80097BC6 0000\n";

static Trapacas trap;
static char lugar[PS2_CAMINHO_MAX];   // pasta de onde veio o TRAPACAS.TXT ("" = lista padrão)
static char lig[PS2_CAMINHO_MAX];     // onde guardar as ligadas ("" = não guarda)
static int ligadas;                   // > 0: aplica a cada quadro
static unsigned antes = 0xFFFFu;      // botões do quadro anterior (ativo em 1)

// ---- endereço do PS1 -> variável do port --------------------------------------
static const Ps2MapaTrapaca* Achar(uint32_t a, int bytes) {
    unsigned lo = 0, hi = g_Ps2MapaTrapacasN;
    while (lo < hi) { // a última entrada com ps1 <= a
        unsigned m = (lo + hi) / 2;
        if (g_Ps2MapaTrapacas[m].ps1 <= a) {
            lo = m + 1;
        } else {
            hi = m;
        }
    }
    if (!lo) {
        return NULL;
    }
    const Ps2MapaTrapaca* e = &g_Ps2MapaTrapacas[lo - 1];
    return a + (uint32_t)bytes <= e->ps1 + e->tam ? e : NULL;
}

static int Conhece(void* ctx, uint32_t a, int bytes, int escrita) {
    (void)ctx;
    (void)escrita; // as variáveis da tabela são todas graváveis (B/D/G/S)
    return Achar(a, bytes) != NULL;
}

// byte a byte: endereço de 16 bits do PS1 pode cair ímpar na variável do PS2
static int Ler(void* ctx, uint32_t a, int bytes, uint16_t* v) {
    (void)ctx;
    const Ps2MapaTrapaca* e = Achar(a, bytes);
    if (!e) {
        return 0;
    }
    const unsigned char* p = e->var + (a - e->ps1);
    *v = bytes == 2 ? (uint16_t)(p[0] | p[1] << 8) : p[0];
    return 1;
}

static int Escrever(void* ctx, uint32_t a, int bytes, uint16_t v) {
    (void)ctx;
    const Ps2MapaTrapaca* e = Achar(a, bytes);
    if (!e) {
        return 0;
    }
    unsigned char* p = e->var + (a - e->ps1);
    p[0] = (unsigned char)v;
    if (bytes == 2) {
        p[1] = (unsigned char)(v >> 8);
    }
    return 1;
}

// ---- arquivos ----------------------------------------------------------------
static int LerTexto(const char* caminho, char* buf, int max) {
    FILE* f = fopen(caminho, "rb");
    if (!f) {
        return -1;
    }
    int n = (int)fread(buf, 1, (size_t)max, f);
    fclose(f);
    return n;
}

// Um buffer só para os textos (o TRAPACAS.TXT, o TRAPACAS.LIG lido e o
// escrito; nunca dois ao mesmo tempo): até 64 trapaças com nome e códigos
static char buf[32 * 1024];
_Static_assert(sizeof(buf) > TRAPACAS_BYTES, "buf menor que o TRAPACAS.TXT");

void Ps2Trapacas_Iniciar(const char* pasta, int no_cd) {
    char* texto = buf;
    char c[PS2_CAMINHO_MAX];
    int n = -1;
    if (snprintf(c, sizeof(c), "%sTRAPACAS.TXT", pasta) < (int)sizeof(c) &&
        Ps2_CaminhoCd(c, sizeof(c))) {
        n = LerTexto(c, texto, TRAPACAS_BYTES + 1);
    }
    if (n >= 0) {
        snprintf(lugar, sizeof(lugar), "%s", pasta);
        kit_trapacas_le(&trap, KIT_TRAP_PS1, texto, trapacas_corte(texto, (size_t)n));
    } else {
        lugar[0] = 0;
        kit_trapacas_le(&trap, KIT_TRAP_PS1, kPadrao, sizeof(kPadrao) - 1);
    }
    int fora = trapacas_confere_cb(&trap, Conhece, NULL);
    if (!no_cd && strncmp(pasta, "cdrom", 5) != 0) {
        if (snprintf(lig, sizeof(lig), "%sTRAPACAS.LIG", pasta) >= (int)sizeof(lig)) {
            lig[0] = 0; // caminho longo demais: não guarda (revisão)
        }
        int k = lig[0] ? LerTexto(lig, buf, (int)sizeof(buf)) : -1;
        if (k > 0) {
            trapacas_liga_salvas(&trap, buf, (size_t)k);
        }
    }
    ligadas = trapacas_ligadas(&trap);
    printf("ps2: trapacas: %d (%s), %d sem endereco no port, %d ligadas, mapa com %u variaveis\n",
           trap.n, lugar[0] ? "TRAPACAS.TXT" : "lista padrao", fora, ligadas,
           g_Ps2MapaTrapacasN);
}

static void Guardar(void) {
    if (!lig[0]) {
        return;
    }
    int n = trapacas_texto_ligadas(&trap, buf, sizeof(buf));
    FILE* f = fopen(lig, "wb");
    int ok = f != NULL;
    if (f) {
        ok = fwrite(buf, 1, (size_t)n, f) == (size_t)n;
        ok = fclose(f) == 0 && ok;
    }
    if (!ok) { // pendrive cheio ou protegido: as ligadas valem só até desligar
        printf("ps2: trapacas: nao gravei %s\n", lig);
    }
}

// Para a tela AJUSTES (ps2_telas.c): quantas ligadas e quantas na lista
int Ps2Trapacas_Ligadas(int* total) {
    if (total) {
        *total = trap.n;
    }
    return ligadas;
}

// A lista aberta pela linha Trapaças da tela AJUSTES (antes do jogo)
void Ps2Trapacas_AbrirLista(void) {
    if (!trap.n) {
        return;
    }
    if (Ps2Telas_ListaTrapacas(&trap, lugar, 0)) {
        Guardar();
    }
    ligadas = trapacas_ligadas(&trap);
}

// ---- a cada quadro (Psyz_VideoVSync, depois de mostrar) -----------------------
void Ps2Trapacas_Quadro(void) {
    kit_controle_estado e;
    unsigned b = 0;
    for (int p = 0; p < 2; p++) {
        if (kit_controle_ler(p, &e)) {
            b |= 0xFFFFu & ~(unsigned)e.botoes;
        }
    }
    // L2+R2+X: 4:3 <-> 16:9 no 480p (o rodapé da tela AJUSTES do kit ensina)
    const unsigned larga = KIT_BOTAO_L2 | KIT_BOTAO_R2 | KIT_BOTAO_X;
    if ((b & larga) == larga && (antes & larga) != larga) {
        Ps2Telas_TrocarTela();
    }
    const unsigned combo = KIT_BOTAO_L2 | KIT_BOTAO_R2 | KIT_BOTAO_SELECT;
    if (trap.n && (b & combo) == combo && (antes & combo) != combo) {
        Ps2Som_Pausar(1);
        if (Ps2Telas_ListaTrapacas(&trap, lugar, 1)) {
            Guardar();
        }
        Ps2Som_Pausar(0);
        ligadas = trapacas_ligadas(&trap);
        printf("ps2: trapacas: %d ligadas\n", ligadas);
        b = 0xFFFFu; // o combo segue apertado: não reabre no quadro seguinte
    }
    antes = b;
    if (trap.n && ligadas) {
        trapacas_aplica_cb(&trap, Ler, Escrever, NULL);
#ifdef PS2_LOG
        // sotn_log.elf: a cada ~30 s, o valor lido de volta no 1º endereço da
        // 1ª ligada (prova a tradução até a variável do jogo)
        static unsigned quadros;
        if (++quadros % 1800u == 1u) {
            for (int k = 0; k < trap.n; k++) {
                if (trap.t[k].ligada && trap.t[k].codigos > 0) {
                    uint16_t v = 0;
                    uint32_t a = trap.t[k].codigo[0].ram;
                    uint8_t tipo = trap.t[k].codigo[0].tipo; // 30/E0/E1: 8 bits
                    int bytes = (tipo == 0x30 || tipo == 0xE0 || tipo == 0xE1) ? 1 : 2;
                    int ok = Ler(NULL, a, bytes, &v);
                    printf("ps2: trapacas: '%s' 0x%06lX = %u%s\n", trap.t[k].nome,
                           (unsigned long)a, (unsigned)v, ok ? "" : " (fora do mapa)");
                    break;
                }
            }
        }
#endif
    }
}
