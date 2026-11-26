// SPDX-License-Identifier: MIT
// Memory card do jogo no PS2. O SOTN usa o cartão do PS1 por arquivos
// ("bu00:BASLUS-00067DRAX00", firstfile/nextfile, erase, format); no PC o
// PsyZ grava isso numa pasta bu00/ (no PS2, no pendrive). Aqui o cartão do
// PS1 é imitado na RAM (cartao_ps1.c, cópia do port do Tekken 3: uma imagem
// de 128 KB no formato .mcr/.mcd dos emuladores) e guardado no memory card
// do PS2 da porta 1, em mc0:/SOTNPS2/SOTN.MCR, com o icon.sys e o ícone 3D
// (cartao_icone.h, ferramentas/gerar_icone.py).
//
// A imagem é lida na partida e de novo quando o cartão é trocado (o jogo
// confere o cartão antes de cada leitura ou save: libcard.c chama
// Ps2Cartao_Conferir). Depois que o jogo grava algo e fica ~1 s sem gravar,
// uma cópia vai para o memory card do PS2 em etapas (kit_cartao_passo, uma
// por quadro: o jogo não para), só se o cartão ainda for o mesmo: a imagem
// inteira de um cartão nunca vai parar em outro. Sem memory card do PS2 na
// porta 1 o jogo vê a porta vazia. A porta 2 do PS1 ("bu10:") fica sempre
// vazia.
//
// Cartão de teste: um SOTN_TESTE.MCR (imagem .mcr de 128 KB, como as dos
// emuladores) na pasta do ELF é usado no lugar do memory card do PS2 e nunca
// é gravado: o save de verdade em mc0: fica intacto. Serve para testar
// pontos do jogo com saves prontos (saves_teste/, ferramentas/ps2_compilar.sh
// SAVE=...); com ESTAGIO, o 1º save dele é aplicado ao entrar na fase
// (spawn_point.c).
//
// As chamadas vêm do plat_unix.c e do libcard.c do PsyZ (patch, só no PS2)
// e do VSync (ps2_gpu.c). Tudo na thread do jogo.
#include <stdio.h>
#include <string.h>

#include "cartao_icone.h"
#include "cartao_ps1.h"
#include "kit/cartao.h"
#include "ps2_interno.h"

#ifdef PS2_TRAPACAS
// edição de teste: pasta própria no mc0 (o save do jogo normal, em SOTNPS2,
// nunca é tocado) e, enquanto ela não tem save, o cartão começa com os saves
// perto dos chefes (SOTN_CHEFES.MCR na pasta do ELF; ferramentas/
// montar_cartao_chefes.py)
#define PASTA "SOTNTST"
#define INICIAL "SOTN_CHEFES.MCR"
#else
#define PASTA "SOTNPS2"
#endif
#define IMAGEM "SOTN.MCR"
#define TESTE "SOTN_TESTE.MCR"
// nome do cartão de teste (o estagio.txt dos builds de teste pode trocar, para
// vários saves ficarem na pasta; ps2_main.c)
static char nome_teste[64] = TESTE;
void Ps2Cartao_NomeTeste(const char* nome) {
    snprintf(nome_teste, sizeof(nome_teste), "%s", nome && nome[0] ? nome : TESTE);
}
#define QUIETO_QUADROS 60u   // ~1 s sem o jogo gravar
#define TENTATIVAS 3         // seguidas; depois espera PAUSA_QUADROS
#define PAUSA_QUADROS 1800u  // ~30 s
#define FD_BASE 0x4000       // fds do cartão: longe dos do newlib

// estado do cartão da porta 1, desde a última leitura
enum { SEM_CARTAO, PRONTO, ILEGIVEL };

static uint8_t copia[MC_TAM] __attribute__((aligned(64)));
static unsigned salvo, visto, quieto, pausa;
static int estado = SEM_CARTAO;
static int precisa_icone, falhas, gravando;
static int recuperar; // a imagem veio de ~SOTN.MCR: regravar SOTN.MCR direto
int g_Ps2CartaoTeste;

// 1 = o arquivo do cartão é igual a 'esperado' (lido em 'copia', que só é
// usada nas gravações, nunca ao mesmo tempo que esta leitura)
static int Igual(const char* caminho, const uint8_t* esperado, int tam) {
    int r;
    if (tam <= 0 || tam > (int)sizeof(copia)) {
        return 0;
    }
    r = kit_cartao_ler(0, caminho, copia, tam);
    return r == tam && !memcmp(copia, esperado, (size_t)tam);
}

#ifdef PS2_TRAPACAS
static char pasta_elf[256]; // Ps2Cartao_Iniciar

// cartão novo da edição de teste: começa com o SOTN_CHEFES.MCR, se houver
// (vai para o mc0 quando o jogo salvar). 1 = carregado em g_mc_imagem.
static int CartaoInicial(void) {
    char c[300];
    size_t n;
    FILE* f;
    snprintf(c, sizeof(c), "%s%s", pasta_elf, INICIAL);
    f = fopen(c, "rb");
    if (!f) {
        return 0;
    }
    n = fread(g_mc_imagem, 1, MC_TAM, f);
    fclose(f);
    if (n != MC_TAM || !mc_valida(g_mc_imagem)) {
        printf("cartao: %s invalido (%u bytes): cartao vazio\n", c, (unsigned)n);
        return 0;
    }
    printf("cartao: cartao novo comecando com %s\n", c);
    return 1;
}
#endif

// Lê a imagem do cartão da porta 1 (que acabou de ser conferido).
static void Carregar(void) {
    int r, r2;
    mc_fechar_todos(); // fds e procura eram da imagem anterior
    g_mc_presente = 0;
    estado = ILEGIVEL;
    gravando = falhas = recuperar = 0;
    pausa = 0;
    r = kit_cartao_ler(0, "/" PASTA "/" IMAGEM, g_mc_imagem, MC_TAM);
    if (r == MC_TAM && mc_valida(g_mc_imagem)) {
        printf("cartao: %s/%s lido\n", PASTA, IMAGEM);
    } else {
        // sem o arquivo, curto ou estranho: a gravação pode ter parado depois
        // de ~SOTN.MCR (completo) ficar pronto (kit/cartao.h)
        r2 = kit_cartao_ler(0, "/" PASTA "/~" IMAGEM, g_mc_imagem, MC_TAM);
        if (r2 == MC_TAM && mc_valida(g_mc_imagem)) {
            printf("cartao: usando ~%s (gravacao interrompida): regravando "
                   "%s\n",
                   IMAGEM, IMAGEM);
            recuperar = 1;
            r = MC_TAM;
        } else if (r == -4 && (r2 == -4 || (r2 >= 0 && r2 < MC_TAM))) {
            r = -4; // nada, ou só o 1º save interrompido no meio: cartão novo
        } else {
            r = -1; // algo ilegível: não mexe
        }
    }
    if (r == -4) {
        printf("cartao: sem save ainda: cartao novo (gravado quando o jogo "
               "salvar)\n");
#ifdef PS2_TRAPACAS
        if (!CartaoInicial())
#endif
            mc_formatar(g_mc_imagem);
    } else if (r != MC_TAM) {
        // erro de leitura ou imagem estranha: não arrisca gravar por cima de
        // um save que pode estar bom; com este cartão o jogo vê a porta vazia
        printf("cartao: %s/%s ilegivel (%d): memory card desligado\n", PASTA,
               IMAGEM, r);
        return;
    }
    // ícone ausente, incompleto ou de outra versão do desenho: grava junto
    // do próximo save
    precisa_icone =
        !Igual("/" PASTA "/" SOTN_ICONE_NOME, kSotnIcone,
               (int)sizeof(kSotnIcone)) ||
        !Igual("/" PASTA "/icon.sys", kSotnIconeSys, (int)sizeof(kSotnIconeSys));
    estado = PRONTO;
    g_mc_presente = 1;
    salvo = visto = g_mc_mudou;
    if (recuperar) {
        salvo--; // grava logo, direto em SOTN.MCR (ver Ps2Cartao_Quadro)
    }
}

// SOTN_TESTE.MCR na pasta do ELF: 1 = válido (já em g_mc_imagem), -1 =
// existe mas está ruim, 0 = não existe (ou, sem aceitar, existe e foi
// ignorado: só o aviso no log)
static int CartaoTeste(const char* pasta, int aceitar) {
    char c[300];
    FILE* f;
    size_t n;
    snprintf(c, sizeof(c), "%s%s", pasta ? pasta : "", nome_teste);
    f = fopen(c, "rb");
    if (!f) {
        return 0;
    }
    if (!aceitar) {
        // build normal: um cartão de teste esquecido na pasta não toma o
        // lugar do memory card de verdade
        fclose(f);
        printf("cartao: %s ignorado (so o build de teste, com SAVE=, usa)\n", c);
        return 0;
    }
    n = fread(g_mc_imagem, 1, MC_TAM, f);
    fclose(f);
    if (n != MC_TAM || !mc_valida(g_mc_imagem)) {
        printf("cartao: TESTE: %s invalido (%u bytes): sem memory card "
               "(o mc0 nao e usado)\n", c, (unsigned)n);
        memset(g_mc_imagem, 0, MC_TAM);
        return -1;
    }
    printf("cartao: TESTE: usando %s (nada e gravado no memory card)\n", c);
    return 1;
}

void Ps2Cartao_Iniciar(const char* pasta, int aceitar_teste) {
    int t;
#ifdef PS2_TRAPACAS
    snprintf(pasta_elf, sizeof(pasta_elf), "%s", pasta ? pasta : "");
#endif
    g_mc_presente = 0;
    g_Ps2CartaoTeste = 0;
    estado = SEM_CARTAO;
    t = CartaoTeste(pasta, aceitar_teste);
    if (aceitar_teste && t == 0) {
        // build de teste sem o SOTN_TESTE.MCR: porta vazia, nunca o mc0 (o
        // teste não pode gravar no memory card de verdade)
        printf("cartao: TESTE: falta o SOTN_TESTE.MCR: sem memory card (o mc0 "
               "nao e usado)\n");
        t = -1;
    }
    if (t) {
        // modo de teste: o memory card do PS2 nem é iniciado; com o arquivo
        // ruim o jogo vê a porta vazia (nunca cai no mc0 de verdade)
        mc_fechar_todos();
        g_Ps2CartaoTeste = 1;
        g_mc_presente = t > 0;
        estado = t > 0 ? PRONTO : ILEGIVEL;
        return;
    }
    if (!kit_cartao_iniciar() || kit_cartao_info(0) < 0) {
        printf("cartao: sem memory card do PS2 na porta 1 (o jogo ve a porta "
               "vazia)\n");
        return;
    }
    Carregar();
}

// Confere o cartão da porta 1 e relê a imagem se ele foi trocado (ou posto
// depois). Um cartão ilegível que continua lá não é relido. 1 = pronto.
static int ConferirPorta1(void) {
    int r;
    if (g_Ps2CartaoTeste) {
        return g_mc_presente; // o cartão de teste não sai (nem entra) na porta
    }
    r = kit_cartao_info(0);
    if (r == -2) {
        return g_mc_presente; // gravando: é o mesmo (conferido ao começar)
    }
    if (r < 0) {
        if (estado != SEM_CARTAO) {
            printf("cartao: memory card tirado da porta 1\n");
        }
        mc_fechar_todos();
        g_mc_presente = 0;
        estado = SEM_CARTAO;
        return 0;
    }
    if (r == 1 || estado == SEM_CARTAO) {
        printf("cartao: memory card %s: lendo de novo\n",
               r == 1 ? "trocado" : "posto");
        Carregar();
    }
    return g_mc_presente;
}

int Ps2Cartao_Conferir(int porta) { return porta == 0 && ConferirPorta1(); }

// Gravação que não deu certo: continua pendente, a próxima tentativa só
// depois de ~1 s (ou ~30 s depois de TENTATIVAS seguidas).
static void Falhou(void) {
    salvo--;
    quieto = 0;
    // Se a falha veio depois de ~SOTN.MCR ficar completo, SOTN.MCR pode já
    // ter sido apagado: ~SOTN.MCR é a única cópia inteira, e o caminho normal
    // começaria apagando ele. Então a próxima vai direto em SOTN.MCR.
    // ('copia' está livre: a próxima tentativa copia a imagem de novo.)
    if (!recuperar && kit_cartao_ler(0, "/" PASTA "/~" IMAGEM, copia,
                                     MC_TAM) == MC_TAM &&
        mc_valida(copia)) {
        printf("cartao: ~%s completo: a proxima tentativa grava %s direto\n",
               IMAGEM, IMAGEM);
        recuperar = 1;
    }
    if (++falhas >= TENTATIVAS) {
        printf("cartao: %d falhas seguidas: tenta de novo em ~30 s\n", falhas);
        falhas = 0;
        pausa = PAUSA_QUADROS;
    }
}

// Uma vez por quadro (VSync do jogo).
void Ps2Cartao_Quadro(void) {
    kit_cartao_arquivo a[3];
    int n = 0;
    if (g_Ps2CartaoTeste) {
        return; // o kit nem foi iniciado; nada é gravado
    }
    kit_cartao_passo();
    if (!g_mc_presente) {
        return;
    }
    if (gravando && !kit_cartao_ocupado()) {
        gravando = 0;
        if (kit_cartao_resultado() == 1) {
            printf("cartao: gravado no memory card do PS2\n");
            precisa_icone = falhas = recuperar = 0;
        } else {
            Falhou();
        }
        return;
    }
    if (pausa) {
        pausa--;
    }
    if (g_mc_mudou != visto) {
        visto = g_mc_mudou;
        quieto = 0;
        return;
    }
    if (pausa || g_mc_mudou == salvo || gravando ||
        (++quieto < QUIETO_QUADROS && !recuperar)) {
        return;
    }
    // só grava no mesmo cartão de onde a imagem veio
    if (!ConferirPorta1() || g_mc_mudou == salvo) {
        return; // tirado, ilegível ou trocado (relido: nada pendente)
    }
    memset(a, 0, sizeof(a));
    memcpy(copia, g_mc_imagem, MC_TAM);
    if (precisa_icone) {
        // o icon.sys por último: só com ele o navegador mostra a pasta
        a[n].nome = SOTN_ICONE_NOME;
        a[n].dados = kSotnIcone;
        a[n].tam = (int)sizeof(kSotnIcone);
        n++;
        a[n].nome = "icon.sys";
        a[n].dados = kSotnIconeSys;
        a[n].tam = (int)sizeof(kSotnIconeSys);
        n++;
    }
    // recuperação: ~SOTN.MCR é a única cópia boa; SOTN.MCR é gravado direto
    // (e continua assim até uma gravação dar certo)
    a[n].nome = IMAGEM;
    a[n].dados = copia;
    a[n].tam = MC_TAM;
    a[n].direto = recuperar;
    n++;
    salvo = g_mc_mudou;
    if (kit_cartao_gravar(0, PASTA, a, n)) {
        gravando = 1;
    } else {
        Falhou(); // recusado pelo kit (não deveria): conta como falha
    }
}

int Ps2Cartao_SaveTeste(int n, void* dst, int tam) {
    int i;
    if (!g_Ps2CartaoTeste || !g_mc_presente || n < 0 || !dst || tam <= 0 ||
        tam > 0x2000) {
        return 0;
    }
    // diretório: quadro i (0x80 bytes), 0x51 = 1º bloco de um arquivo; o
    // bloco começa com o cabeçalho "SC" do PS1
    for (i = 1; i < 16; i++) {
        const uint8_t* d = &g_mc_imagem[0x80 * i];
        const uint8_t* b = &g_mc_imagem[0x2000 * i];
        if (d[0] == 0x51 && !memcmp(d + 0xA, "BASLUS-00067DRAX", 16) &&
            b[0] == 'S' && b[1] == 'C' && n-- == 0) {
            memcpy(dst, b, (size_t)tam);
            return 1;
        }
    }
    return 0;
}

// ---- chamadas do PsyZ (plat_unix.c, libcard.c) ----

// Porta do PS1 de "buPC:..." (P = porta, C = cartão do multitap), -1 se o
// caminho não é do memory card.
static int Porta(const char* caminho) {
    if (!caminho || caminho[0] != 'b' || caminho[1] != 'u' || !caminho[2] ||
        !caminho[3] || caminho[4] != ':') {
        return -1;
    }
    if (caminho[2] < '0' || caminho[2] > '1' || caminho[3] != '0') {
        return 9; // multitap ou porta inválida: nunca há cartão
    }
    return caminho[2] - '0';
}

int Ps2Cartao_E(const char* caminho) { return Porta(caminho) >= 0; }

static int Presente(const char* caminho) {
    return Porta(caminho) == 0 && g_mc_presente;
}

int Ps2Cartao_Abrir(const char* caminho, int modo) {
    int fd;
    if (!Presente(caminho)) {
        return -1;
    }
    fd = mc_abrir(caminho + 5, (uint32_t)modo);
    return fd < 0 ? -1 : FD_BASE + fd;
}

int Ps2Cartao_Fd(int fd) { return fd >= FD_BASE && fd < FD_BASE + MC_FDS; }

long Ps2Cartao_Ler(int fd, void* buf, long n) {
    return n < 0 ? -1 : mc_ler(fd - FD_BASE, buf, (uint32_t)n);
}

int Ps2Cartao_Escrever(int fd, const void* buf, int n) {
    return n < 0 ? -1 : mc_escrever(fd - FD_BASE, buf, (uint32_t)n);
}

long Ps2Cartao_Posicionar(int fd, long pos, int de) {
    if (de != 0 && de != 1) {
        return -1; // SEEK_END: a BIOS do PS1 também não tem
    }
    return mc_posicionar(fd - FD_BASE, (int32_t)pos, de);
}

int Ps2Cartao_Fechar(int fd) {
    return mc_fechar(fd - FD_BASE) < 0 ? -1 : 0;
}

// mc_primeiro/mc_proximo preenchem a DIRENTRY da BIOS (0x28 bytes: nome[20],
// attr, tamanho, ...); aqui vira Ps2CartaoEntrada
static int Entrada(int achou, const uint8_t* e, Ps2CartaoEntrada* dst) {
    if (!achou || !dst) {
        return 0;
    }
    memcpy(dst->nome, e, 20);
    dst->nome[20] = '\0';
    dst->attr = (int)(e[0x14] | e[0x15] << 8 | e[0x16] << 16 |
                      (unsigned)e[0x17] << 24);
    dst->tamanho = (int)(e[0x18] | e[0x19] << 8 | e[0x1A] << 16 |
                         (unsigned)e[0x1B] << 24);
    return 1;
}

int Ps2Cartao_Primeiro(const char* caminho, Ps2CartaoEntrada* entrada) {
    uint8_t e[0x28];
    if (!Presente(caminho)) {
        return 0;
    }
    return Entrada(mc_primeiro(caminho + 5, e), e, entrada);
}

int Ps2Cartao_Proximo(Ps2CartaoEntrada* entrada) {
    uint8_t e[0x28];
    return Entrada(mc_proximo(e), e, entrada);
}

int Ps2Cartao_Apagar(const char* caminho) {
    if (!Presente(caminho)) {
        return 0;
    }
    return mc_apagar(caminho + 5);
}

int Ps2Cartao_Formatar(const char* caminho) {
    if (!Presente(caminho)) {
        return 0;
    }
    mc_formatar_cartao();
    return 1;
}
