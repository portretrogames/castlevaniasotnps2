// SPDX-License-Identifier: MIT
// As telas do SOTN antes do jogo. Desde 21/12/2026 as telas novas (as do port do Yu-Gi-Oh FM e do Tekken 3,
// modelo do kit 0.36.0) com a arte do próprio SOTN lida do disco (ajustes_sotn.c, tema_sotn.c): o título e o
// "Apoie o projeto" depois da vinheta da Retrogames (kit/abertura.h, só a vinheta), a tela AJUSTES, o "a
// imagem apareceu?" e a lista de trapaças. Sem o disco montado, as do kit (kit/ajustes.h), e a tela de erro
// quando falta um arquivo continua a do kit (sem disco não há arte). O quadro é desenhado pela CPU e vai para
// a tela (Ps2Tela_MostrarRgb); os botões vêm do kit_controle e o som do kit_som.
// Compilado no alvo psyz_ps2_os (includes do ps2sdk).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit/abertura.h"
#include "kit/ajustes.h"
#include "kit/cartao.h"
#include "kit/controle.h"
#include "kit/som.h"
#include "kit/teste_video.h"
#include "kit/trapacas.h"
#include "ajustes_sotn.h"
#include "intro_qr.h"
#include "ps2_interno.h"
#include "psyz/os.h" // Psyz_OsNowUs
#include "tema_sotn.h"

extern unsigned char msx[]; // fonte 8x8 da libdebug do PS2SDK (-ldebug)

// Um quadro por VBlank, como o kit pede: espera o próximo VBlank e só então
// manda o quadro (tela de buffer único: desenhar no meio da varredura rasga).
// O contador cai no relógio do EE sem a interrupção; 50 ms de prazo para um
// contador parado não segurar o boot (revisão).
static void MostraTam(uint32_t* q, int w, int h, int brilho) {
    unsigned v = Ps2Tela_VBlanks();
    uint32_t t0 = Psyz_OsNowUs();
    while (Ps2Tela_VBlanks() == v && Psyz_OsNowUs() - t0 < 50000u) {
    }
    Ps2Tela_MostrarRgb(q, w, h, brilho);
}

static void Mostra(void* ctx, uint32_t* q, int brilho) {
    (void)ctx;
    MostraTam(q, KIT_ABERTURA_W, KIT_ABERTURA_H, brilho);
}

// As telas novas são de 320 x 240.
static void MostraTema(uint32_t* q, int brilho) { MostraTam(q, TA_W, TA_H, brilho); }

// ---- o tema do disco (tema_sotn.c): lido uma vez, do .bin montado (Ps2Iso) ----
static int LerIso(void* ctx, const char* nome, long pos, void* dst, int n) {
    (void)ctx;
    FILE* f = Ps2Iso_Abrir(nome);
    if (!f) {
        return 0;
    }
    int lidos = fseek(f, pos, SEEK_SET) == 0 ? (int)fread(dst, 1, (size_t)n, f) : 0;
    fclose(f);
    return lidos;
}

static const TemaSotn* Tema(void) {
    static TemaSotn tema; // ~160 KB, fixo: nada de alocar
    static int estado;    // 0 = não tentou, 1 = lido, -1 = sem
    if (estado == 0 && Ps2Iso_Montado()) {
        estado = tema_sotn_le(&tema, LerIso, NULL) ? 1 : -1;
        printf("ps2: telas: tema do disco %s\n", estado > 0 ? "lido" : "NAO lido (telas do kit)");
        ta_tema(estado > 0 ? &tema : NULL);
    }
    return estado > 0 ? &tema : NULL;
}

// Botões seguros agora nos dois controles, ativo em 1 (o kit_controle dá ativo em 0)
static unsigned Segurando(void) {
    kit_controle_estado e;
    unsigned b = 0;
    for (int p = 0; p < 2; p++) {
        if (kit_controle_ler(p, &e)) {
            b |= 0xFFFFu & ~(unsigned)e.botoes;
        }
    }
    return b;
}

static unsigned Botoes(void* ctx) {
    (void)ctx;
    unsigned b = Segurando(), r = 0;
    if (b & KIT_BOTAO_START) {
        r |= KIT_ABERTURA_START;
    }
    if (b & KIT_BOTAO_X) {
        r |= KIT_ABERTURA_X;
    }
    return r;
}

static int SomLivre(void* ctx) {
    (void)ctx;
    return (int)kit_som_livre();
}

static void SomManda(void* ctx, const int16_t* estereo, int quadros) {
    (void)ctx;
    if (quadros > 0) {
        kit_som_enviar(estereo, (unsigned)quadros);
    }
}

// Silêncio no lugar livre: o IOP repete o que ficou na fila se nada chega
static void Silencio(void) {
    if (kit_som_pronto()) {
        kit_som_livre();
        kit_som_completar(PS2_SOM_HZ / 10);
    }
}

// O que muda de port para port nas telas do kit (nome, pasta do pendrive e do
// memory card; 16:9 = a imagem 4:3 com faixas pretas no 480p; o jogo ainda não
// tem tradução: o idioma muda só as telas)
static void JogoDoKit(void) {
    static const KitAjustesJogo j = {"CASTLEVANIA SOTN", "SOTN", "SOTNPS2", 0, 1};
    kit_ajustes_jogo(&j);
}

// ---- tela AJUSTES (kit/ajustes.h): vídeo 240p/480p, 16:9 no 480p, idioma das
// telas e trapaças. Fica em AJUSTES.TXT ao lado do ELF (pendrive) ou, na ISO, no
// memory card (mc0:/SOTNPS2/AJUSTES.TXT, só se o save do jogo já está lá: uma
// pasta sem o icon.sys aparece como dado estragado no navegador do PS2).
typedef struct {
    int video;      // 0 = 240p, 1 = 480p
    int tela;       // 0 = 4:3, 1 = 16:9 (só no 480p)
    int idioma;     // 0 = português, 1 = inglês (as telas do port)
    int confirmado; // 1 = a TV já mostrou esse vídeo
} Escolha;

static char aj_arquivo[PS2_CAMINHO_MAX]; // "" = pendrive não; ver aj_mc
static int aj_mc;        // 1 = ISO: o memory card
static int aj_pronta;    // Ps2Telas_Pasta chamada (o jogo vai começar)
static int sem_ajustes;  // tela de erro: só a tela, sem perguntar nada
static int aj_host;      // host: (bancada/PCSX2)
static Escolha atual = {0, 0, 0, 0};
#define AJ_PASTA_MC "SOTNPS2"
#define AJ_NOME "AJUSTES.TXT"


void Ps2Telas_Abertura(void) {
    static int feita;
    if (feita || g_Ps2SemAbertura) {
        return;
    }
    feita = 1;
    // som antes da thread do ps2_som.c (que só nasce no Psyz_AudioInit, na
    // mesma thread, depois do primeiro VSync): o kit_som_iniciar de lá encontra
    // o audsrv pronto. Sem VBlank, sem som.
    int som = 0;
#ifndef PS2_SEM_SOM
    som = Ps2Tela_TemVBlank() && kit_som_iniciar((int)PS2_SOM_HZ);
#endif
    KitAbertura a = {
        .titulo1 = "Castlevania",
        .titulo2 = "Symphony of the Night",
        .versao = Ps2_VersaoCurta(),
        .apoio3 = NULL,
        .apoio4 = NULL,
        .ctx = NULL,
        .mostra = Mostra,
        .botoes = Botoes,
        .taxa_som = som ? (int)PS2_SOM_HZ : 0,
        .som_livre = SomLivre,
        .som_manda = SomManda,
        .so_vinheta = Tema() != NULL, // com o tema: o título e o apoio são os novos (abaixo)
    };
    JogoDoKit();
    printf("ps2: abertura do kit (som %s)\n", som ? "ligado" : "desligado");
    Ps2_LogAgora();
    kit_abertura(&a);
    if (a.so_vinheta) {
        // o título (~4 s) e o apoio (X/START depois de 1 s; sozinho em 20 s), como nas telas do Yu-Gi-Oh
        enum { TITULO = 240, APOIO_MIN = 60, APOIO_MAX = 60 * 20 };
        uint32_t* q = Ps2Tela_QuadroRgb();
        unsigned antes = Segurando();
        int saindo = -1;
        for (int f = 0;; f++) {
            unsigned b = Segurando(), novos = b & ~antes;
            antes = b;
            if (f < TITULO && (novos & KIT_BOTAO_START)) {
                f = TITULO;
            }
            int g = f - TITULO, brilho = 128;
            if (saindo < 0 && g >= APOIO_MIN && (novos & (KIT_BOTAO_START | KIT_BOTAO_X))) {
                saindo = f;
            }
            if (saindo < 0 && g >= APOIO_MAX) {
                saindo = f;
            }
            Silencio();
            if (g < 0) {
                ta_titulo(q, msx, Ps2_VersaoCurta(), f);
                brilho = f < 20 ? f * 128 / 20 : f >= TITULO - 20 ? (TITULO - f) * 128 / 20 : 128;
            } else {
                ta_apoio(q, msx, g, g >= APOIO_MIN, &intro_qr[0][0], INTRO_QR_N);
                brilho = g < 20 ? g * 128 / 20 : 128;
            }
            if (saindo >= 0) {
                brilho = 128 - (f - saindo) * 128 / 20;
                if (f - saindo > 20) {
                    break;
                }
            }
            MostraTema(q, brilho < 0 ? 0 : brilho);
        }
    }
    Silencio(); // sai com a fila do IOP só de silêncio
    printf("ps2: abertura do kit: fim\n");
    Ps2_LogAgora();
}

// A tela de erro do kit até X/START; sem controle, volta sozinha ao carregador
// depois de 60 s pelo relógio (como no Tekken; contar quadros esticaria com o
// contador de VBlank parado)
typedef struct {
    const char* arquivo; // erro de arquivo (kit_ajustes_erro_disco)...
    const char* detalhe;
    const char* titulo;  // ...ou título e linhas (kit_ajustes_erro)
    const char* const* linhas;
    int n;
} Erro;

static void TelaDeErro(const Erro* e) {
    enum { W = KIT_ABERTURA_W, H = KIT_ABERTURA_H };
    Ps2_LogAgora();
    sem_ajustes = 1; // a tela de erro não pergunta o modo de vídeo
    Ps2Gpu_IniciarTela();
    uint32_t* q = Ps2Tela_QuadroRgb(); // fixo: nada de alocar (revisão)
    JogoDoKit();
    // só vale o botão apertado depois que a tela apareceu
    unsigned antes = 0xFFFFu;
    uint32_t t0 = Psyz_OsNowUs();
    for (int f = 0; Psyz_OsNowUs() - t0 < 60000000u; f++) {
        unsigned b = Segurando();
        if ((b & ~antes) & (KIT_BOTAO_START | KIT_BOTAO_X)) {
            break;
        }
        antes = b;
        Silencio();
        if (e->arquivo) {
            kit_ajustes_erro_disco(q, msx, 0, e->arquivo, e->detalhe, f);
        } else {
            kit_ajustes_erro(q, msx, e->titulo, e->linhas, e->n, f);
        }
        Mostra(NULL, q, 128);
    }
    memset(q, 0, sizeof(uint32_t) * W * H);
    Mostra(NULL, q, 128); // sai com a tela em preto
}

// A lista de trapaças: a nova com o tema, a do kit sem ele.
static void ListaDesenha(uint32_t* q, const ListaTrapacas* l, int f) {
    if (Tema()) {
        static TaTrapaca ta[TRAPACA_MAX];
        int n = l->n > TRAPACA_MAX ? TRAPACA_MAX : l->n;
        for (int i = 0; i < n; i++) {
            ta[i].nome = l->itens[i].nome;
            ta[i].ligada = l->itens[i].ligada;
            ta[i].valida = l->itens[i].valida;
        }
        ta_trapacas(q, msx, ta, n, l->marcada, l->lugar, l->no_jogo, l->idioma, f);
        MostraTema(q, 128);
        return;
    }
    kit_ajustes_trapacas(q, msx, l, f, NULL);
    Mostra(NULL, q, 128);
}

int Ps2Telas_ListaTrapacas(void* trapacas, const char* lugar, int no_jogo) {
    enum { W = KIT_ABERTURA_W, H = KIT_ABERTURA_H };
    Trapacas* t = trapacas;
    static FormatoTrapaca itens[TRAPACA_MAX];
    uint32_t* q = Ps2Tela_QuadroRgb(); // fixo: nada de alocar no meio do jogo (revisão)
    JogoDoKit();
    int marcada = 0, mudou = 0;
    unsigned antes = Segurando(); // o L2+R2+SELECT que abriu continua apertado
    uint32_t parado = Psyz_OsNowUs();
    for (int f = 0;; f++) {
        unsigned b = Segurando(), novos = b & ~antes;
        antes = b;
        if (novos) {
            parado = Psyz_OsNowUs();
        }
        if (novos & (KIT_BOTAO_START | KIT_BOTAO_CIRCULO)) {
            break; // a tela diz "O: volta ao jogo"
        }
        if (Psyz_OsNowUs() - parado > 60000000u) {
            break; // um minuto sem tocar em nada: volta ao jogo
        }
        if ((novos & KIT_BOTAO_CIMA) && marcada > 0) {
            marcada--;
        }
        if ((novos & KIT_BOTAO_BAIXO) && marcada < t->n - 1) {
            marcada++;
        }
        if ((novos & KIT_BOTAO_X) && marcada < t->n && t->t[marcada].codigos > 0) {
            t->t[marcada].ligada = !t->t[marcada].ligada;
            mudou = 1;
        }
        for (int i = 0; i < t->n; i++) {
            itens[i].nome = t->t[i].nome;
            itens[i].ligada = t->t[i].ligada;
            itens[i].valida = t->t[i].codigos > 0;
        }
        ListaTrapacas l = {itens, t->n, marcada, atual.idioma,
                           lugar[0] ? lugar : "lista padrao (troque com o TRAPACAS.TXT)", no_jogo != 0};
        // sem Silencio(): no jogo a thread do ps2_som.c manda o silêncio
        // (Ps2Som_Pausar) e ela usa o envio sem esperar, que não se mistura
        ListaDesenha(q, &l, f);
    }
    // o jogo não pode receber o O/START que fechou a lista: espera soltar (até 2 s)
    uint32_t t0 = Psyz_OsNowUs();
    ListaTrapacas l = {itens, t->n, marcada, atual.idioma, "", no_jogo != 0};
    for (int f = 0; Segurando() && Psyz_OsNowUs() - t0 < 2000000u; f++) {
        // o buffer foi convertido no lugar ao mostrar: desenha de novo
        l.lugar = lugar[0] ? lugar : "lista padrao (troque com o TRAPACAS.TXT)";
        ListaDesenha(q, &l, f);
    }
    return mudou;
}

void Ps2Telas_Erro(const char* arquivo, const char* detalhe) {
    printf("ps2: tela de erro: falta %s (%s)\n", arquivo, detalhe ? detalhe : "-");
    Erro e = {arquivo, detalhe, NULL, NULL, 0};
    TelaDeErro(&e);
}

void Ps2Telas_ErroIso(void) {
    static const char* const linhas[] = {
        "Esta ISO nao tem o disco do jogo",
        "(DISK1.CUE, DISK1.BIN, DISK1_2.BIN).",
        "",
        "Faca a ISO de novo pelo Criador do port",
        "com o seu disco do Castlevania (USA).",
        "X ou START: volta",
    };
    printf("ps2: tela de erro: ISO sem o disco\n");
    Erro e = {NULL, NULL, "ISO SEM O JOGO", linhas, (int)(sizeof(linhas) / sizeof(linhas[0]))};
    TelaDeErro(&e);
}
int Ps2Telas_Idioma(void) { return atual.idioma; }

void Ps2Telas_Pasta(const char* pasta, int no_cd) {
    aj_pronta = 1;
    aj_host = strncmp(pasta, "host", 4) == 0;
    aj_mc = no_cd || strncmp(pasta, "cdrom", 5) == 0;
    aj_arquivo[0] = 0;
    if (!aj_mc && snprintf(aj_arquivo, sizeof(aj_arquivo), "%s" AJ_NOME, pasta) >= (int)sizeof(aj_arquivo)) {
        aj_arquivo[0] = 0; // caminho longo demais: não guarda
    }
}

// "video=480p", "tela=16:9", "idioma=pt", "confirmado=1" (uma por linha). 1 = leu.
static int Interpretar(const char* t, int n, Escolha* e) {
    char linha[64];
    int i = 0, achou = 0;
    while (i < n) {
        int k = 0;
        while (i < n && t[i] != '\n' && t[i] != '\r') {
            if (k < (int)sizeof(linha) - 1) {
                linha[k++] = t[i];
            }
            i++;
        }
        while (i < n && (t[i] == '\n' || t[i] == '\r')) {
            i++;
        }
        linha[k] = 0;
        if (!strcmp(linha, "video=240p")) {
            e->video = 0, achou = 1;
        } else if (!strcmp(linha, "video=480p")) {
            e->video = 1, achou = 1;
        } else if (!strcmp(linha, "tela=4:3")) {
            e->tela = 0;
        } else if (!strcmp(linha, "tela=16:9")) {
            e->tela = 1;
        } else if (!strcmp(linha, "idioma=pt")) {
            e->idioma = 0;
        } else if (!strcmp(linha, "idioma=en")) {
            e->idioma = 1;
        } else if (!strcmp(linha, "confirmado=1")) {
            e->confirmado = 1;
        }
    }
    return achou;
}

static int Texto(const Escolha* e, char* t, int cap) {
    return snprintf(t, (size_t)cap,
                    "# Ajustes do Castlevania SOTN PS2 (tela AJUSTES no comeco do jogo)\n"
                    "video=%s\ntela=%s\nidioma=%s\nconfirmado=%d\n",
                    e->video ? "480p" : "240p", e->tela ? "16:9" : "4:3", e->idioma ? "en" : "pt",
                    e->confirmado ? 1 : 0);
}

static int Ler(Escolha* e) {
    char t[512];
    int n = -1;
    if (aj_arquivo[0]) {
        FILE* f = fopen(aj_arquivo, "rb");
        if (f) {
            n = (int)fread(t, 1, sizeof(t) - 1, f);
            fclose(f);
        }
    } else if (aj_mc) {
        n = kit_cartao_ler(0, "/" AJ_PASTA_MC "/" AJ_NOME, t, (int)sizeof(t) - 1);
    }
    if (n <= 0) {
        return 0;
    }
    t[n] = 0;
    return Interpretar(t, n, e);
}

// 1 = gravou. Pendrive na hora; memory card em etapas (até ~5 s), sem o jogo
// rodando ainda (nada mais usa o cartão agora).
static int Gravar(const Escolha* e) {
    static char t[256];
    int n = Texto(e, t, (int)sizeof(t));
    if (n <= 0 || n >= (int)sizeof(t)) {
        return 0;
    }
    if (aj_arquivo[0]) {
        FILE* f = fopen(aj_arquivo, "wb");
        int ok = f != NULL;
        if (f) {
            ok = fwrite(t, 1, (size_t)n, f) == (size_t)n;
            ok = fclose(f) == 0 && ok;
        }
        printf("ps2: ajustes: %s %s\n", ok ? "gravei" : "NAO gravei", aj_arquivo);
        return ok;
    }
    if (!aj_mc) {
        return 0;
    }
    char icone[8];
    if (kit_cartao_ler(0, "/" AJ_PASTA_MC "/icon.sys", icone, (int)sizeof(icone)) <= 0) {
        printf("ps2: ajustes: sem o save do jogo no memory card, nao gravei\n");
        return 0;
    }
    kit_cartao_arquivo a = {AJ_NOME, t, n, 0};
    if (!kit_cartao_gravar(0, AJ_PASTA_MC, &a, 1)) {
        return 0;
    }
    uint32_t t0 = Psyz_OsNowUs();
    while (kit_cartao_ocupado() && Psyz_OsNowUs() - t0 < 5000000u) {
        kit_cartao_passo();
    }
    int ok = !kit_cartao_ocupado() && kit_cartao_resultado() == 1;
    printf("ps2: ajustes: %s mc0:/" AJ_PASTA_MC "/" AJ_NOME "\n", ok ? "gravei" : "NAO gravei");
    return ok;
}

static int ModoDe(const Escolha* e) { return e->video ? PS2_TELA_480P : PS2_TELA_240P; }

// X ou START em 10 s: a TV mostra a imagem no modo novo
static int Confirma(int video) {
    uint32_t* q = Ps2Tela_QuadroRgb();
    unsigned antes = Segurando();
    for (int f = 0; f < 10 * 60; f++) {
        unsigned b = Segurando(), novos = b & ~antes;
        antes = b;
        if (f > 20 && (novos & (KIT_BOTAO_X | KIT_BOTAO_START))) {
            return 1;
        }
        if (Tema()) {
            ta_confirma(q, msx, video, atual.idioma, 10 - f / 60, f);
            MostraTema(q, f < 15 ? f * 128 / 15 : 128);
        } else {
            kit_ajustes_confirma(q, msx, video, atual.idioma, 10 - f / 60, f);
            Mostra(NULL, q, f < 15 ? f * 128 / 15 : 128);
        }
    }
    return 0;
}

// Linha cinza do rodapé: onde ficam os ajustes, no idioma da tela
static const char* Situacao(int idioma) {
    static char s[96];
    if (aj_arquivo[0]) {
        snprintf(s, sizeof(s), "%s: %s", idioma ? "Settings" : "Ajustes", aj_arquivo);
    } else if (aj_mc) {
        snprintf(s, sizeof(s), "%s", idioma ? "Settings: memory card (" AJ_PASTA_MC ")"
                                            : "Ajustes: memory card (" AJ_PASTA_MC ")");
    } else {
        snprintf(s, sizeof(s), "%s",
                 idioma ? "Nowhere to save the settings." : "Sem lugar para salvar os ajustes.");
    }
    return s;
}

// A tela AJUSTES até X/START em JOGAR (ou o fim da contagem). Muda 'e'.
static void Tela(Escolha* e, int contagem, const char* aviso) {
    uint32_t* q = Ps2Tela_QuadroRgb();
    int tot = 0, lig = Ps2Trapacas_Ligadas(&tot);
    Ajustes a = {contagem ? AJUSTE_JOGAR : AJUSTE_VIDEO, e->video, e->tela, e->idioma, -1, lig, tot,
                 aviso, Situacao(e->idioma)};
    unsigned antes = Segurando();
    int saindo = -1;
    for (int f = 0;; f++) {
        unsigned b = Segurando(), novos = b & ~antes;
        antes = b;
        if (saindo < 0 && novos) {
            contagem = 0;
            int dir = (novos & KIT_BOTAO_ESQUERDA) ? -1 : (novos & KIT_BOTAO_DIREITA) ? 1 : 0;
            if (a.linha == AJUSTE_TRAPACAS && (novos & (KIT_BOTAO_X | KIT_BOTAO_DIREITA))) {
                Ps2Trapacas_AbrirLista();
                a.trapacas = Ps2Trapacas_Ligadas(&a.trapacas_total);
                antes = Segurando();
            } else if (novos & (KIT_BOTAO_X | KIT_BOTAO_START)) {
                saindo = f;
            } else if (novos & (KIT_BOTAO_CIMA | KIT_BOTAO_BAIXO)) {
                a.linha = (a.linha + ((novos & KIT_BOTAO_CIMA) ? AJUSTE_LINHAS - 1 : 1)) % AJUSTE_LINHAS;
            } else if (dir && a.linha != AJUSTE_JOGAR && a.linha != AJUSTE_TRAPACAS) {
                if (a.linha == AJUSTE_VIDEO) {
                    a.video = !a.video;
                }
                if (a.linha == AJUSTE_TELA && formato_16_9_vale(a.video)) {
                    a.tela = !a.tela; // 16:9 só no 480p
                }
                if (a.linha == AJUSTE_IDIOMA) {
                    a.idioma = !a.idioma;
                    atual.idioma = a.idioma; // a lista de trapaças abre no idioma novo
                    a.situacao = Situacao(a.idioma);
                }
                a.aviso = NULL;
            }
        }
        if (saindo < 0 && contagem && f >= 5 * 60) {
            saindo = f;
        }
        a.segundos = contagem ? 5 - f / 60 : -1;
        if (Tema()) {
            TaAjustes ta = {a.linha, a.video, a.tela, a.idioma, a.segundos, a.aviso, a.situacao, a.trapacas};
            ta_desenha(q, msx, &ta, f);
        } else {
            kit_ajustes(q, msx, &a, f);
        }
        int brilho = f < 15 ? f * 128 / 15 : 128;
        if (saindo >= 0) {
            brilho = 128 - (f - saindo) * 128 / 15;
            if (f - saindo > 15) {
                break;
            }
        }
        if (Tema()) {
            MostraTema(q, brilho < 0 ? 0 : brilho);
        } else {
            Mostra(NULL, q, brilho < 0 ? 0 : brilho);
        }
    }
    e->video = a.video;
    e->tela = a.tela;
    e->idioma = a.idioma;
}

int Ps2Telas_Ajustes(int* larga) {
    *larga = 0;
    int v = 0, t = 0, entrelacado = 0;
    if (kit_teste_video(&v, &t, &entrelacado)) {
        // ELF de teste da bancada (kit 0.17.0): o modo do teste, sem perguntar nem gravar
#ifdef KIT_TESTE_VIDEO
        printf("ps2: tela: modo de teste %s (kit/teste_video.h)\n", kit_teste_video_nome(KIT_TESTE_VIDEO));
#endif
        *larga = t;
        return entrelacado ? PS2_TELA_480I_240 : v ? PS2_TELA_480P : PS2_TELA_240P;
    }
    if (sem_ajustes) {
        return PS2_TELA_MENU; // tela de erro: sempre no 480i, que toda TV mostra
    }
    Escolha salvo = {0, 0, 0, 0};
    int tem = aj_pronta && Ler(&salvo);
    atual = salvo;
    const int conhecido = tem && salvo.confirmado;
    if (!aj_pronta || g_Ps2SemAbertura || (aj_host && !tem)) {
        // antes do main, teste automático (AUTO_START/ESTAGIO) ou a bancada sem
        // AJUSTES.TXT: sem tela; o modo salvo e confirmado, ou o 480i de sempre
        printf("ps2: ajustes: sem a tela (%s)\n", conhecido ? "modo salvo" : "480i");
        if (conhecido) {
            *larga = salvo.tela && salvo.video;
            return ModoDe(&salvo);
        }
        return PS2_TELA_MENU;
    }
    JogoDoKit();
    char aviso_txt[64];
    const char* aviso = NULL;
    int recusou[2] = {0, 0}; // 240p, 480p que a TV não mostrou nesta vez
    int contagem = conhecido;
    Escolha e = salvo;
    printf("ps2: ajustes: %s (video %s, tela %s)\n", tem ? "lidos" : "sem arquivo",
           salvo.video ? "480p" : "240p", salvo.tela ? "16:9" : "4:3");
    Ps2_LogAgora();
    for (;;) {
        Tela(&e, contagem, aviso);
        atual.idioma = e.idioma;
        contagem = 0;
        aviso = NULL;
        // o vídeo que esta TV já mostrou entra direto; um novo pergunta
        // (depois de um modo recusado nesta vez, todo modo pergunta: a TV pode ser outra)
        if (conhecido && e.video == salvo.video && !recusou[0] && !recusou[1]) {
            e.confirmado = 1;
            break;
        }
        if (Ps2Tela_AbrirModo(ModoDe(&e), 0) == 0 && Confirma(e.video)) {
            e.confirmado = 1;
            break;
        }
        snprintf(aviso_txt, sizeof(aviso_txt),
                 e.idioma ? "The TV did not show %s. Pick another." : "A TV não mostrou o %s. Escolha outro.",
                 e.video ? "480p" : "240p");
        aviso = aviso_txt;
        printf("ps2: ajustes: %s nao confirmado\n", e.video ? "480p" : "240p");
        recusou[e.video] = 1;
        if (Ps2Tela_AbrirModo(PS2_TELA_MENU, 0) != 0) {
            return PS2_TELA_MENU; // sem tela: o InitPlatform tenta de novo e desiste
        }
        if (recusou[0] && recusou[1]) {
            // nem 240p nem 480p apareceram: joga no 480i destas telas (nada é
            // gravado; no próximo boot a tela AJUSTES pergunta de novo)
            printf("ps2: ajustes: a TV nao mostrou 240p nem 480p: jogo no 480i\n");
            atual = e;
            atual.confirmado = 0; // o L2+R2+X do jogo não grava um modo que falhou
            Ps2_LogAgora();
            return PS2_TELA_MENU;
        }
    }
    atual = e;
    if (!tem || e.video != salvo.video || e.tela != salvo.tela || e.idioma != salvo.idioma ||
        !salvo.confirmado) {
        Gravar(&e);
    }
    *larga = e.tela && e.video;
    printf("ps2: ajustes: jogo em %s%s\n", e.video ? "480p" : "240p", *larga ? " 16:9" : "");
    Ps2_LogAgora();
    return ModoDe(&e);
}

// L2+R2+X no jogo (ps2_trapacas.c): troca 4:3/16:9 no 480p e guarda no pendrive
void Ps2Telas_TrocarTela(void) {
    if (Ps2Tela_Modo() != PS2_TELA_480P) {
        return; // 16:9 só no 480p
    }
    atual.tela = !Ps2Tela_EhLarga();
    Ps2Tela_Larga(atual.tela);
    if (aj_arquivo[0] && atual.confirmado) {
        // na ISO o memory card fica para a tela AJUSTES (o jogo usa o cartão).
        // Som parado enquanto grava no pendrive, como o TRAPACAS.LIG (revisão)
        Ps2Som_Pausar(1);
        Gravar(&atual);
        Ps2Som_Pausar(0);
    }
}
