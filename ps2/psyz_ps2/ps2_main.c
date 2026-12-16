// SPDX-License-Identifier: MIT
// main() do port no PS2 (no PC o main fica em src/pc/main.c, que no PS2 sai
// com #ifndef __PS2__). Compilado junto com ps2_os.c (includes do ps2sdk).
//
// Estrutura esperada na pasta do ELF (host: no PCSX2/PS2Link, mass: no pendrive),
// padrão dos ports da Retrogames:
//   sotn.elf (e sotn_log.elf)
//   disk1.cue + disk1.bin (faixa 1) + disk1_2.bin (faixa 2)   o disco do usuário
// Sem disk1.cue vale qualquer .cue da pasta (o .cue diz os nomes dos .bin), e
// ainda o jeito antigo disks/sotn.us.cue. Os arquivos do jogo (o src/pc abre
// "disks/us/DRA.BIN"...) saem de dentro do .bin (ps2_iso.c); a pasta extraída
// disks/us só é usada se a imagem não abrir.
//
// Ordem no console (igual ao port do Tekken, kit/): reinicia o IOP e carrega os
// módulos USB embutidos (kit_arm_preparar), espera o pendrive montar, abre o
// log (só no sotn_log.elf), liga o controle. No PCSX2 (host:) o IOP fica como
// está. Depois muda a pasta atual para a do ELF: o jogo abre caminhos relativos.
#include <kernel.h>
#include <sifrpc.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "kit/armazenamento.h"
#include "kit/controle.h"
#include "kit/diagnostico.h"
#include "ps2_interno.h"
#include "psyz/os.h" // Psyz_OsNowUs (ps2_os.c)

int Main(int argc, char* argv[]); // src/pc/main.c

#define DISCO "disk1.cue"                 // padrão dos ports
#define DISCO_ANTIGO "disks/sotn.us.cue" // até a V26

static void SemBarraFinal(char* p);
#ifdef PS2_AUTO_START
static void LerEstagio(const char* pasta);
static char est_fase[32], est_save[64];
#endif

// Grava o log no pendrive na hora (sotn_log.elf): os passos do boot até a
// tela, para um travamento ali deixar rastro (V30: tela preta sem log).
void Ps2_LogAgora(void) {
#ifdef PS2_LOG
    printf("ps2: t=%lu ms\n", (unsigned long)(Psyz_OsNowUs() / 1000u));
    kit_log_gravar();
#endif
}

// Escolhe o .cue na pasta atual (depois do chdir): disk1.cue, senão o 1º .cue
// da pasta, senão o jeito antigo. Devolve o nome (relativo) em 'saida'.
static void AcharCue(const char* pasta, char* saida, size_t tam) {
    FILE* f = fopen(DISCO, "r");
    if (f) {
        fclose(f);
        snprintf(saida, tam, "%s", DISCO);
        return;
    }
    char sem_barra[PS2_CAMINHO_MAX];
    snprintf(sem_barra, sizeof(sem_barra), "%s", pasta);
    SemBarraFinal(sem_barra);
    DIR* d = opendir(sem_barra);
    if (d) {
        struct dirent* e;
        while ((e = readdir(d)) != NULL) {
            size_t n = strlen(e->d_name);
            if (e->d_name[0] == '.') {
                continue; // ocultos (o macOS cria "._disk1.cue")
            }
            if (n > 4 && strcasecmp(e->d_name + n - 4, ".cue") == 0 && n < tam) {
                snprintf(saida, tam, "%s", e->d_name);
                closedir(d);
                return;
            }
        }
        closedir(d);
    }
    snprintf(saida, tam, "%s", DISCO_ANTIGO);
}

#ifdef PS2_AUTO_START
// estagio.txt (só builds de teste): 1ª linha útil = a fase ou o ponto, como o
// ESTAGIO= (bo6, rbo2-arena...); "SAVE <arquivo>" = o cartão de teste (um .mcr
// na mesma pasta). '#' comenta. Nome com caractere estranho é ignorado.
static int NomeOk(const char* s, int ponto) {
    if (!*s) {
        return 0;
    }
    for (; *s; s++) {
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') ||
              (*s >= '0' && *s <= '9') || *s == '-' || *s == '_' ||
              (ponto && *s == '.'))) {
            return 0;
        }
    }
    return 1;
}

static void LerEstagio(const char* pasta) {
    char c[PS2_CAMINHO_MAX + 16], lin[96], a[96], b[96];
    snprintf(c, sizeof(c), "%sestagio.txt", pasta);
    FILE* f = fopen(c, "r");
    if (!f) {
        return;
    }
    while (fgets(lin, sizeof(lin), f)) {
        if (!strchr(lin, '\n') && !feof(f)) {
            // linha longa demais: descarta o resto e a linha inteira
            int ch;
            while ((ch = fgetc(f)) != '\n' && ch != EOF) {
            }
            printf("ps2: estagio.txt: linha longa ignorada\n");
            continue;
        }
        lin[strcspn(lin, "\r\n")] = 0;
        int k = sscanf(lin, "%95s %95s", a, b);
        if (k < 1 || a[0] == '#') {
            continue;
        }
        if (!strcmp(a, "SAVE")) {
            if (k == 2 && strlen(b) < sizeof(est_save) && NomeOk(b, 1) &&
                strcmp(b, ".") && strcmp(b, "..")) {
                snprintf(est_save, sizeof(est_save), "%s", b);
            } else {
                printf("ps2: estagio.txt: SAVE ignorado\n");
            }
        } else if (!est_fase[0] && strlen(a) < sizeof(est_fase) && NomeOk(a, 0)) {
            snprintf(est_fase, sizeof(est_fase), "%s", a);
        } else {
            printf("ps2: estagio.txt: linha ignorada: %s\n", lin);
        }
    }
    fclose(f);
    printf("ps2: estagio.txt: fase '%s', save '%s'\n", est_fase, est_save);
}
#endif

// ISO do criador comum (kit 0.13): o OPL roda o ELF como cdrom0:\SOTN_000.01;1
// e os arquivos do jogo estão na raiz do disco com o nome ISO9660 (maiúsculas,
// ";1"). Ver ps2_interno.h.
int Ps2_CaminhoCd(char* c, size_t tam) {
    if (strncmp(c, "cdrom", 5) != 0) {
        return 1;
    }
    char* nome = strrchr(c, '\\');
    char* b = strrchr(c, '/');
    if (!nome || (b && b > nome)) {
        nome = b;
    }
    if (!nome) {
        nome = strchr(c, ':');
    }
    if (!nome) {
        return 1;
    }
    for (char* p = nome + 1; *p; p++) {
        if (*p >= 'a' && *p <= 'z') {
            *p -= 'a' - 'A';
        }
    }
    if (!strchr(nome, ';')) {
        size_t n = strlen(c);
        if (n + 3 > tam) {
            return 0;
        }
        memcpy(c + n, ";1", 3);
    }
    return 1;
}

// pasta do ELF sem a barra final: "mass:/APPS/SOTN/" -> "mass:/APPS/SOTN",
// "host:" fica "host:" (chdir quer o dispositivo com os dois pontos)
static void SemBarraFinal(char* p) {
    size_t n = strlen(p);
    if (n > 1 && p[n - 1] == '/' && p[n - 2] != ':') {
        p[n - 1] = '\0';
    }
}

// Versão (ferramentas/ps2_compilar.sh): V<nº de commits> (<commit>), "+" se o
// código tinha mudança sem commit. A linha inteira também fica no ELF: o
// ps2_pacote.sh lê dela a versão para o title.cfg e o VERSAO.txt.
#ifndef PS2_VERSAO
#define PS2_VERSAO "sem versão"
#endif
// used: o pacote lê a linha do ELF mesmo que um dia o printf saia
static const char g_Ps2Versao[] __attribute__((used)) = "SOTN-PS2 " PS2_VERSAO;

// Marca de build de teste ou diagnóstico: os empacotadores recusam um ELF com
// ela (ferramentas/comum_pacote.sh, MARCA_TESTE). Antes procuravam o nome da
// pasta do cartão de teste.
#if defined(PS2_AUTO_START) || defined(PS2_TRAPACAS) || defined(PS2_CARTAO_TESTE) ||       \
    defined(PS2_ESTAGIO) || defined(PS2_FORCAR_IOP) || defined(PS2_SUJAR_RAM) ||           \
    defined(PS2_CHECA_ALINHAMENTO) || defined(PS2_SEM_XA) || defined(PS2_SEM_SOM) ||        \
    defined(PS2_LOG_IMEDIATO) || defined(PS2_SOFTWARE) || defined(PS2_MONITOR) ||           \
    defined(KIT_TESTE_VIDEO) || defined(PS2_SPU_SOFTWARE)
#define PS2_BUILD_TESTE 1
static const char g_Ps2MarcaTeste[] __attribute__((used)) = "SOTN-PS2 BUILD DE TESTE";
#endif

int g_Ps2SemAbertura; // ps2_interno.h

// "SOTN-PS2 V115 (abc1234)+" -> "V115+" (abertura do kit)
const char* Ps2_VersaoCurta(void) {
    static char v[24];
    if (!v[0]) {
        const char* s = g_Ps2Versao + sizeof("SOTN-PS2 ") - 1;
        size_t k = strcspn(s, " +");
        if (s[0] != 'V' || k + 2 > sizeof(v)) {
            snprintf(v, sizeof(v), "sem versão");
        } else {
            memcpy(v, s, k);
            v[k] = s[strlen(s) - 1] == '+' ? '+' : 0;
            v[k + 1] = 0;
        }
    }
    return v;
}

#ifdef PS2_SUJAR_RAM
// Diagnóstico (ps2_compilar.sh SUJAR_RAM=1): o PCSX2 começa com a RAM zerada,
// o console não (restos do wLaunchELF/OPL). Enche a RAM livre (acima do heap
// atual, abaixo da pilha do main no topo) com lixo, para um bug de memória
// não inicializada aparecer também no emulador.
static void SujarRam(void) {
    char* ini = (char*)sbrk(0);
    char* fim = (char*)0x1F00000; // 1 MB de folga para a pilha do main
    if (ini < fim) {
        memset(ini, 0xA5, (size_t)(fim - ini));
    }
    printf("ps2: SUJAR_RAM: %p..%p com 0xA5\n", (void*)ini, (void*)fim);
}
#endif

int main(int argc, char* argv[]) {
    static char pasta[256], caminho[300];
#ifdef PS2_SUJAR_RAM
    SujarRam();
#endif
    const char* elf = argc > 0 && argv[0] ? argv[0] : "host:sotn.elf";
    // de dentro da ISO do criador (OPL, aba de jogos): o disco está no cdrom0:,
    // não há pendrive para esperar nem pasta para gravar
    const int no_cd = strncmp(elf, "cdrom", 5) == 0;
    SifInitRpc(0);
    printf("ps2: Castlevania SOTN port (Retrogames) %s, compilado em %s %s\n",
           g_Ps2Versao, __DATE__, __TIME__);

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
    if (arm == KIT_ARM_OK && no_cd) {
        achou = 1; // pasta = "cdrom0:\" (kit_arm_pasta_do_elf)
    } else if (arm == KIT_ARM_OK) {
        // O pendrive leva alguns segundos para montar. Se o carregador não
        // passou a pasta no argv[0] (ou passou host: com FORCAR_IOP), tenta
        // também a pasta padrão do OPL no USB.
        // Pastas candidatas: a do ELF (se o argv[0] trouxe uma que não seja
        // host:) e as padrões do OPL. Usa a pasta onde o disco aparecer.
        static const char* const padroes[] = {"mass:/APPS/SOTN/", "mass:APPS/SOTN/"};
        // em cada pasta: o disco no padrão novo, o antigo ou o próprio ELF
        // (com um .cue de outro nome a pasta é achada pelo ELF)
        static const char* const marcas[] = {DISCO, DISCO_ANTIGO, "sotn.elf", "sotn_log.elf"};
        enum { NM = sizeof(marcas) / sizeof(marcas[0]) };
        static char pastas[3][sizeof(pasta)], cands[3 * NM][sizeof(pasta) + 32];
        static char achado[sizeof(pasta) + 32];
        const char* lista[3 * NM + 1];
        int np = 0;
        if (tem_pasta && strncmp(pasta, "host", 4) != 0) {
            snprintf(pastas[np++], sizeof(pastas[0]), "%s", pasta);
        }
        for (int i = 0; i < 2; i++) {
            snprintf(pastas[np++], sizeof(pastas[0]), "%s", padroes[i]);
        }
        // ordem: o disco em qualquer pasta antes do ELF (o kit devolve o 1º da
        // lista que abrir): pasta com disco ganha da pasta só com o ELF
        int nc = 0;
        for (int m = 0; m < NM; m++) {
            for (int i = 0; i < np; i++) {
                snprintf(cands[nc], sizeof(cands[0]), "%s%s", pastas[i], marcas[m]);
                lista[nc] = cands[nc];
                nc++;
            }
        }
        lista[nc] = NULL;
        achou = kit_arm_esperar(lista, 10000u, achado, sizeof(achado)) == KIT_ARM_OK;
        for (int i = 0; achou && i < nc; i++) {
            if (strcmp(achado, cands[i]) == 0) {
                snprintf(pasta, sizeof(pasta), "%s", pastas[i % np]);
                break;
            }
        }
#ifdef PS2_FORCAR_IOP
        // teste no PCSX2: depois do reinício do IOP o host: continua valendo
        if (!achou) {
            snprintf(caminho, sizeof(caminho), "%s%s", pasta, DISCO);
            const char* const host[] = {caminho, NULL};
            achou = kit_arm_esperar(host, 1000u, NULL, 0) == KIT_ARM_OK;
        }
#endif
    }
#ifdef PS2_LOG
    if (arm == KIT_ARM_OK && !no_cd) { // o disco não se grava
        // versão no nome (sotn_log_V21.txt): um log por versão, sem confundir
        // (só o "V21", mais o "+" de código sem commit)
        const char* num = Ps2_VersaoCurta(); // "V21" ou "V21+" (código sem commit)
        if (num[0] != 'V') {
            num = "sem_versao"; // sem espaço no nome do arquivo
        }
        snprintf(caminho, sizeof(caminho), "%ssotn_log_%s.txt", pasta, num);
        if (kit_log_iniciar(caminho)) {
            printf("ps2: %s, compilado em %s %s, log em %s\n", g_Ps2Versao, __DATE__,
                   __TIME__, caminho);
            fputs(kit_arm_mensagens(), stdout);
        }
        // vigia: onde cada thread está, a cada ~1 s, em arquivo à parte
        snprintf(caminho, sizeof(caminho), "%ssotn_vigia_%s.txt", pasta, num);
        Ps2Vigia_Iniciar(caminho);
        Ps2Excecao_Instalar();
    }
#endif
    // depois do log aberto: no console o que sai antes dele não fica em lugar nenhum
    printf("ps2: ELF em '%s', pasta '%s', armazenamento %d (%s)\n", elf, pasta, arm,
           arm == KIT_ARM_OK ? "USB" : arm == KIT_ARM_HOST ? "host" : "ERRO");
    if (arm == KIT_ARM_OK && !achou) {
        printf("ps2: ERRO: não achei a pasta do jogo (o %s e o disco ao lado do ELF)\n",
               DISCO);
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
    // memory card: depois do controle (usa o rom0:SIO2MAN que ele carrega)
    g_Ps2Passo = "main: Ps2Cartao_Iniciar";
    int aceitar_teste = 0;
#ifdef PS2_CARTAO_TESTE
    aceitar_teste = 1; // build com SAVE=: aceita o SOTN_TESTE.MCR
#endif
#ifdef PS2_AUTO_START
    // build de teste: estagio.txt na pasta escolhe a fase e o save sem
    // recompilar (no console, sem copiar de novo o sotn_dados.elf)
    LerEstagio(pasta);
    if (est_save[0]) {
        Ps2Cartao_NomeTeste(est_save);
        aceitar_teste = 1;
    }
#endif
    Ps2Cartao_Iniciar(pasta, aceitar_teste);
    Ps2Trapacas_Iniciar(pasta, no_cd); // TRAPACAS.TXT ao lado do ELF ou a lista padrão
    Ps2Telas_Pasta(pasta, no_cd);      // AJUSTES.TXT ao lado do ELF (na ISO, o memory card)
    Ps2_LogAgora();

    // pasta atual = pasta do ELF (o jogo abre "disks/..." relativo)
    // (no cdrom0: os caminhos vão completos, sem chdir)
    SemBarraFinal(pasta);
    int mudou = !no_cd && chdir(pasta) == 0;
    printf("ps2: chdir('%s') %s\n", pasta, mudou ? "ok" : "FALHOU");
    Ps2_LogAgora();
    // Caminho do ELF para reler os overlays: com dispositivo ("host:", "mass:")
    // ou absoluto vale de qualquer pasta; relativo, depois do chdir só o nome.
    const char* guardar = elf;
    if (mudou && !strchr(elf, ':') && elf[0] != '/') {
        const char* barra = strrchr(elf, '/');
        guardar = barra ? barra + 1 : elf;
    }
    // Soma do .data de cada overlay, antes de qualquer um rodar: a releitura
    // só copia o que bater com ela.
    Ps2Modulos_Assinar();
    printf("ps2: somas dos overlays prontas\n");
    Ps2_LogAgora();
    // O próprio ELF tem os overlays? O comprimido (ps2-packer) não: os
    // segmentos dele são o stub e os dados comprimidos. O pacote leva ao lado
    // o ELF sem compressão (sotn_dados.elf), só para reler os .data.
    // Na ISO do criador vai o ELF sem compressão (confere sozinho); o
    // SOTN_DADOS.ELF no disco fica para quando o criador levar os dois.
    const char* dados = no_cd ? "cdrom0:\\SOTN_DADOS.ELF;1" : PS2_ELF_DADOS;
    if (!Ps2_ElfConfere(guardar)) {
        if ((mudou || no_cd) && Ps2_ElfConfere(dados)) {
            guardar = dados;
            printf("ps2: overlays relidos de %s\n", dados);
        } else {
            printf("ps2: AVISO: nem o ELF nem um %s deste build têm os overlays: "
                   "reabrir uma fase não reinicia o .data dela\n", PS2_ELF_DADOS);
#ifndef PS2_BUILD_TESTE
            // no jogo de entrega isso estraga as fases revisitadas: o jogador
            // fica sabendo agora, não no meio do castelo (desembaraçar 4.3)
            Ps2Telas_Erro(PS2_ELF_DADOS, "o sotn.elf comprimido precisa dele ao lado");
            return 1;
#endif
            guardar = "";
        }
    }
    if (strlen(guardar) >= sizeof(g_Ps2CaminhoElf)) {
        printf("ps2: caminho do ELF longo demais, overlays não serão relidos\n");
    } else {
        strcpy(g_Ps2CaminhoElf, guardar);
    }

    // o disco: .cue na pasta do ELF; os arquivos do jogo saem de dentro do .bin
    static char cue[PS2_CAMINHO_MAX];
    printf("ps2: procurando o .cue\n");
    Ps2_LogAgora();
    g_Ps2Passo = "AcharCue";
    if (no_cd) {
        snprintf(cue, sizeof(cue), "%sDISK1.CUE;1", pasta); // cdrom0:\DISK1.CUE;1
    } else {
        AcharCue(mudou ? pasta : ".", cue, sizeof(cue));
    }
    printf("ps2: disco: %s\n", cue);
    Ps2_LogAgora();
    g_Ps2Passo = "Ps2Iso_Montar";
    if (!Ps2Iso_Montar(cue)) {
#ifdef PS2_BUILD_TESTE
        printf("ps2: usando a pasta extraída disks/us (a imagem não abriu)\n");
#else
        // jogo de entrega: sem o disco, a tela do kit diz o que pôr e onde, em
        // vez de seguir para uma tela preta (desembaraçar 4.1)
        if (no_cd) {
            Ps2Telas_ErroIso(); // a ISO veio sem o disco: refazer pelo Criador
        } else {
            Ps2Telas_Erro("disk1.bin", "disk1.cue + disk1.bin + disk1_2.bin (o seu disco)");
        }
        return 1;
#endif
    }

    // argumentos do jogo (src/pc/main.c): o disco sempre; o resto, se vier
    static char* args[16];
    int n = 0;
    args[n++] = "sotn";
    args[n++] = "--disk";
    args[n++] = cue;
    // teste: entra direto numa área (opção --stage da versão PC), ex. nz0, ou
    // num ponto com nome (--spawn-point, os nomes têm '-'), ex. np3-save. O
    // estagio.txt (builds de teste) vale mais que o ESTAGIO= do build.
    const char* estagio = NULL;
#ifdef PS2_ESTAGIO
    estagio = PS2_ESTAGIO;
#endif
#ifdef PS2_AUTO_START
    if (est_fase[0]) {
        estagio = est_fase;
    }
#endif
#ifdef PS2_AUTO_START
    g_Ps2SemAbertura = 1; // teste automático: direto ao jogo
#endif
    if (estagio) {
        g_Ps2SemAbertura = 1;
        args[n++] = strchr(estagio, '-') ? "--spawn-point" : "--stage";
        args[n++] = (char*)estagio;
    }
    for (int i = 1; i < argc && n < 15; i++) {
        args[n++] = argv[i];
    }
    args[n] = NULL;
    printf("ps2: começando o jogo\n");
    Ps2_LogAgora();
    g_Ps2Passo = "Main";
    int r = Main(n, args);
    g_Ps2Passo = "Main terminou"; // a vigia mostra (o log pode não chegar)
    printf("ps2: Main terminou com %d\n", r);
#ifdef PS2_LOG
    kit_log_gravar();
#endif
    SleepThread();
    return r;
}
