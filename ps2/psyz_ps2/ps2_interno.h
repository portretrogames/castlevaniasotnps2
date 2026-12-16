// SPDX-License-Identifier: MIT
// Globais internas do backend PS2 compartilhadas entre arquivos. Só C puro:
// é incluído tanto pelos arquivos com headers do PsyZ quanto pelos com headers
// do ps2sdk (ps2_os.c, ps2_main.c).
#ifndef PS2_INTERNO_H
#define PS2_INTERNO_H

#include <stdint.h>
#include <stdio.h> // FILE (Ps2Iso_Abrir)

#define PS2_CAMINHO_MAX 256

// ps2_gpu.c: VSyncs do jogo desde o boot (o controle automático usa)
extern unsigned int g_Ps2QuadrosTotal;
// build AUTO_START: grava a VRAM (sombra) num arquivo (roteiro "V", ps2_resto.c)
void Ps2Gpu_DespejarVram(const char* nome);

// ps2_tela.c (gsKit): tela do PS2 e VBlank de verdade
// Modos: as telas (AJUSTES) no 480i de 448 linhas; o jogo em 240p ou 480p
// (16:9 com faixas pretas só no 480p); o 480i com o quadro do 240p é só do
// teste da bancada (kit/teste_video.h)
enum { PS2_TELA_MENU = 0, PS2_TELA_240P = 1, PS2_TELA_480P = 2, PS2_TELA_480I_240 = 3 };
// Abre o modo (a 1ª vez também o DMA e o VBlank). Só antes de IniciarDesenho.
int Ps2Tela_AbrirModo(int modo, int larga); // 0 = ok
int Ps2Tela_Modo(void);
// sombra: VRAM do PS1 na RAM (fonte das texturas de 4/8 bits do gs_render)
// usar_gs 0: só a tela (desenho por software); 1: também a VRAM no GS.
// Depois dele o modo não muda mais (a memória do GS fica repartida).
int Ps2Tela_IniciarDesenho(const unsigned short* sombra, int usar_gs); // 0 = ok
void Ps2Tela_Larga(int larga); // 16:9 com faixas pretas (no 480p; senão 4:3)
int Ps2Tela_EhLarga(void);
unsigned int Ps2Tela_VBlanks(void); // VBlanks desde a 1ª Ps2Tela_AbrirModo
// mostra o retângulo (x, y, w, h) da VRAM do PS1 (1024x512, 16 bits) na tela
// inteira; vram NULL = tela preta. cor24: a área é de 24 bits (vídeos)
void Ps2Tela_Mostrar(const unsigned short* vram, int x, int y, int w, int h,
                     int cor24);
// mostra direto da VRAM do PS1 guardada no GS (desenho pelo gs_render)
void Ps2Tela_MostrarGs(int x, int y, int w, int h);

int Ps2Tela_TemVBlank(void); // 1 = interrupção de VBlank instalada
// quadro 0x00RRGGBB das telas do kit, brilho 0..128, na tela inteira
void Ps2Tela_MostrarRgb(const uint32_t* q, int w, int h, int brilho);
// buffer fixo de 320x224 para as telas do kit (o da textura); mostrar com
// Ps2Tela_MostrarRgb, que converte no lugar
uint32_t* Ps2Tela_QuadroRgb(void);

// ps2_telas.c: telas comuns do kit 0.11 (abertura da Retrogames antes do jogo).
// Chamado uma vez pelo InitPlatform (ps2_gpu.c), com a tela pronta.
void Ps2Telas_Abertura(void);
// Tela de erro do kit ("não achei o jogo": onde pôr 'arquivo'), até X/START ou
// ~60 s; quem chama volta ao carregador. Inicia a tela se ainda não estiver.
void Ps2Telas_Erro(const char* arquivo, const char* detalhe);
// O mesmo para a ISO do criador sem o disco dentro: "faça a ISO de novo" (não
// há pasta para copiar nada)
void Ps2Telas_ErroIso(void);
// Lista de trapaças do kit, modal (o jogo para): X liga/desliga, O/START volta.
// 1 = alguma mudou. Volta só com todos os botões soltos. 'trapacas' é o
// Trapacas do kit/trapacas.h (struct sem nome: não dá para declarar aqui sem
// puxar o kit para o alvo do jogo).
// no_jogo: aberta com L2+R2+SELECT (1) ou pela tela AJUSTES (0)
int Ps2Telas_ListaTrapacas(void* trapacas, const char* lugar, int no_jogo);
// Tela AJUSTES (kit/ajustes.h): Pasta = de onde vem/para onde vai o AJUSTES.TXT
// (pasta do ELF; na ISO, o memory card), chamada pelo main antes do jogo.
// Ajustes: chamada pelo InitPlatform com a tela no modo das telas; devolve o
// modo do jogo (PS2_TELA_*) e se é 16:9. Sem tela no ELF de teste da bancada
// (KIT_TESTE_VIDEO), na tela de erro, no AUTO_START/ESTAGIO e no host: sem o
// AJUSTES.TXT (o 480i de sempre).
void Ps2Telas_Pasta(const char* pasta, int no_cd);
int Ps2Telas_Ajustes(int* larga);
int Ps2Telas_Idioma(void); // 0 = português, 1 = inglês (as telas do port)
void Ps2Telas_TrocarTela(void); // L2+R2+X no jogo: 4:3 <-> 16:9 (só no 480p)

// ps2_trapacas.c: trapaças GameShark (kit 0.14.0) pela tabela gerada no build.
// Iniciar: depois do cartão (pasta do ELF, ou cdrom0:\ na ISO); Quadro: a cada
// VSync, depois de mostrar (abre a lista com L2+R2+SELECT e aplica as ligadas).
void Ps2Trapacas_Iniciar(const char* pasta, int no_cd);
void Ps2Trapacas_Quadro(void);
int Ps2Trapacas_Ligadas(int* total); // ligadas (e o total da lista)
void Ps2Trapacas_AbrirLista(void);   // a lista pela tela AJUSTES


// ps2_gpu.c: a tela do PS2 pronta (o InitPlatform do PsyZ; sem efeito na 2ª vez)
void Ps2Gpu_IniciarTela(void);
// ps2_main.c: 1 = pular a abertura (build de teste com AUTO_START/ESTAGIO)
extern int g_Ps2SemAbertura;
// ps2_main.c: "V115" (ou "V115+", "sem versão"), para as telas
const char* Ps2_VersaoCurta(void);

// Taxa da saída de som (audsrv). Uma só para o jogo (ps2_som.c) e as telas do
// kit (ps2_telas.c): o kit_som_iniciar só vale na primeira chamada.
#define PS2_SOM_HZ 48000u

// ps2_som.c: som (SPU do PsyZ -> audsrv), thread acordada a cada VBlank
int Ps2Som_Iniciar(void); // 1 = som ligado
void Ps2Som_Travar(void); // recursiva (Psyz_AudioLock)
void Ps2Som_Destravar(void);
void Ps2Som_Pausar(int pausado);
extern volatile int g_Ps2SomThread; // -1 = sem thread
// estatísticas desde a chamada anterior (zeradas a cada leitura, menos fila
// e ajuste, que são o último valor)
typedef struct {
    unsigned us, spu_us;    // tempo na thread e só na SPU do PsyZ
    unsigned acordou;       // vezes que a thread trabalhou
    unsigned quadros;       // quadros de 48 kHz gerados
    unsigned descartado;    // quadros jogados fora (anel cheio ou atraso grande)
    unsigned ocupado;       // VBlanks com o envio anterior ainda em voo
    unsigned dif;           // quadros com esquerda != direita (estéreo de fato)
    unsigned fila;          // fila do IOP + anel na última conferência
    unsigned silencio;      // quadros de silêncio repostos (fila quase vazia)
    int ajuste;             // quadros a mais/menos por VBlank (malha fechada)
    int spu2;               // 1 = SPU do PS1 na SPU2 (ps2_spu2.c)
    unsigned spu2_pacotes, spu2_bytes, spu2_regs; // mandados ao IOP
    unsigned spu2_ressinc, spu2_fila; // ressincronizações (total), itens na fila
} Ps2SomEst;
void Ps2Som_Estatisticas(Ps2SomEst* e);
// ps2_spu2.c: SPU do PS1 no chip de som do PS2 (SPU_SOFT=1 desliga)
int Ps2Spu2_Iniciar(void);
int Ps2Spu2_Ativa(void);
void Ps2Spu2_Enviar(void); // thread de som, a cada VBlank
void Ps2Spu2_Estatisticas(unsigned* pacotes, unsigned* bytes, unsigned* regs,
                          unsigned* ressinc, unsigned* fila_agora);

// ps2_xa.c: música XA lida adiantada numa thread (o libcd do PsyZ, patch, usa)
int Ps2Xa_Iniciar(int prioridade); // 1 = thread criada (chamado pelo ps2_som.c)
int Ps2Xa_Pronto(void);
// pede os setores do canal (filtro: CdlModeSF ligado) a partir de setor_arq
// (setor dentro do arquivo) = setor_abs (do disco)
// filme = 1: modo vídeo (.STR): lê todos os setores e guarda também os de
// vídeo (Ps2Xa_ProximoVideo)
void Ps2Xa_Comecar(const char* caminho, long setor_arq, int setor_abs, int filtro,
                   int arq, int canal, int filme);
void Ps2Xa_Parar(void);
// 1 = setor copiado; 0 = ainda não chegou; -1 = parado ou fim do trecho
// (outro canal); -2 = fim do arquivo ou erro de leitura
int Ps2Xa_Proximo(unsigned char* setor, int* setor_abs);
// modo vídeo: próximo setor de vídeo (os 2048 bytes de dados) em ordem. 1 =
// copiado; 0 = ainda não chegou; -1 = parado, sem modo vídeo ou fim do arquivo.
// ger: número do pedido (muda a cada Comecar/Parar)
int Ps2Xa_ProximoVideo(unsigned char* dados, int* setor_abs, unsigned* ger);
unsigned Ps2Xa_Geracao(void);
// ps2_filme.c: entrega os setores de vídeo ao anel do libcd (StGetNext), no
// ritmo do disco (150 setores/s); chamado pelo StGetNext (patch do PsyZ)
void Ps2Filme_Bombear(void);
// PlayMovie: Comecar no início; SemQuadroMs = tempo desde o último quadro
// completo (leitura parada, .STR cortado: o filme acaba em vez de travar)
void Ps2Filme_Comecar(void);
unsigned Ps2Filme_SemQuadroMs(void);
extern int g_Ps2CdFilme; // CdRead2 com CdlModeStream: o próximo ReadS é filme
// totais desde o início (quem lê faz a diferença): setores lidos do pendrive
// e vezes que o som pediu um setor que ainda não tinha chegado
void Ps2Xa_Estatisticas(unsigned* lidos, unsigned* faltas);

// ps2_main.c: grava o log no pendrive na hora (só no sotn_log.elf; senão nada)
void Ps2_LogAgora(void);

// ps2_vigia.c (só no sotn_log.elf): grava a cada ~1 s onde cada thread está
// num arquivo à parte. Os passos são textos fixos (literais), sem cópia.
void Ps2Vigia_Iniciar(const char* arquivo);
extern volatile int g_Ps2VigiaThread;      // -1 = sem vigia (o VBlank acorda)
extern const char* volatile g_Ps2Passo;    // thread do jogo
// ps2_excecao.c (sotn_log.elf): exceção do EE vai para o log (causa, EPC...)
void Ps2Excecao_Instalar(void);
void Ps2Excecao_Texto(char* s, unsigned n); // "-" ou causa/EPC/... (vigia)
extern const char* volatile g_Ps2PassoSom; // thread de som
extern const char* volatile g_Ps2PassoXa;  // thread da música
extern volatile unsigned g_Ps2SomVoltas;   // voltas da thread de som
int Ps2Xa_Thread(void);                    // id da thread da música, -1 sem ela
void Ps2Gpu_Tela(char* s, size_t n);       // ps2_gpu.c: área mostrada e contagens

// ps2_cartao.c: memory card do PS1 ("bu00:") imitado na RAM e guardado no
// memory card do PS2 (porta 1). Iniciar depois do controle (rom0:SIO2MAN).
// pasta = pasta do ELF ("host:", "mass:/APPS/SOTN/"): lá pode haver um
// cartão de teste (SOTN_TESTE.MCR, ver ps2_cartao.c), usado só se
// aceitar_teste (build com SAVE=); no build normal ele é ignorado
void Ps2Cartao_Iniciar(const char* pasta, int aceitar_teste);
// outro nome para o cartão de teste (antes do Ps2Cartao_Iniciar)
void Ps2Cartao_NomeTeste(const char* nome);
#if defined(PS2_AUTO_START) || defined(PS2_TRAPACAS)
// modo deus (linha DEUS do roteiro.txt ou o menu de trapaças;
// src/pc/spawn_point.c)
extern int g_Ps2Deus;
#endif
#ifdef PS2_TRAPACAS
// edição de teste (ps2_compilar.sh TRAPACAS=1, src/pc/ps2_trapacas.c): botões
// da porta 1 como o kit lê (KIT_BOTAO_*, ativos em 1) e, com o menu aberto,
// o jogo recebe "nada apertado" (Psyz_PadsPoll, ps2_resto.c)
extern uint16_t g_Ps2PadTrapaca;
extern int g_Ps2PadBloqueado;
#endif
extern int g_Ps2CartaoTeste; // 1 = modo de teste (SOTN_TESTE.MCR): nada vai para o mc0
// n-ésimo save do SOTN no cartão de teste (bloco inteiro, SaveData do jogo)
// copiado em dst; 0 = não há
int Ps2Cartao_SaveTeste(int n, void* dst, int tam);
void Ps2Cartao_Quadro(void);              // uma vez por quadro (VSync)
int Ps2Cartao_E(const char* caminho);     // 1 = "buXY:..."
// porta do PS1 (0/1): confere o memory card do PS2 (relê se foi trocado);
// 1 = há cartão. Para o _card_info/_card_load do jogo (libcard.c).
int Ps2Cartao_Conferir(int porta);
int Ps2Cartao_Abrir(const char* caminho, int modo); // fd ou -1
int Ps2Cartao_Fd(int fd);                 // 1 = fd do cartão
long Ps2Cartao_Ler(int fd, void* buf, long n);
int Ps2Cartao_Escrever(int fd, const void* buf, int n);
long Ps2Cartao_Posicionar(int fd, long pos, int de); // de: 0 início, 1 atual
int Ps2Cartao_Fechar(int fd);
typedef struct {
    char nome[21]; // até 20 letras + 0
    int attr;
    int tamanho; // bytes (blocos de 8 KB)
} Ps2CartaoEntrada;
// firstfile/nextfile: 1 = achou (entrada preenchida), 0 = acabou
int Ps2Cartao_Primeiro(const char* caminho, Ps2CartaoEntrada* entrada);
int Ps2Cartao_Proximo(Ps2CartaoEntrada* entrada);
int Ps2Cartao_Apagar(const char* caminho);  // 1 = apagou
int Ps2Cartao_Formatar(const char* caminho); // 1 = formatou

// ps2_iso.c: arquivos do jogo de dentro da imagem (.bin da faixa 1)
int Ps2Iso_Montar(const char* cue); // 1 = ISO9660 achado no 1º FILE do .cue
int Ps2Iso_Montado(void);
// "BIN/F_TITLE0.BIN" -> FILE* só de leitura; NULL se não existe
FILE* Ps2Iso_Abrir(const char* caminho);
unsigned Ps2Iso_Leituras(void); // idas ao pendrive (só cresce)

// ps2_main.c: rodando de dentro da ISO do criador comum (o ELF é
// cdrom0:\SOTN_000.01;1), os arquivos do jogo estão na raiz do disco com o
// nome ISO9660: "cdrom0:\disk1.bin" -> "cdrom0:\DISK1.BIN;1". Outros caminhos
// (mass:, host:, relativos) ficam como estão. 0 = não coube em 'tam'.
int Ps2_CaminhoCd(char* caminho, size_t tam);

// ps2_modulos.c: caminho do ELF, para reler o .data dos overlays ao reabrir.
// Preenchido pelo ps2_main.c depois do chdir (ajusta caminho relativo).
extern char g_Ps2CaminhoElf[PS2_CAMINHO_MAX];
// ELF sem compressão que vai ao lado do sotn.elf comprimido (ps2-packer):
// os segmentos do comprimido não têm os overlays para reler
#define PS2_ELF_DADOS "sotn_dados.elf"
// 1 = o ELF em `caminho` é deste build (compara amostras dos .data dos
// overlays com a memória; só vale antes de abrir qualquer overlay)
int Ps2_ElfConfere(const char* caminho);
// soma do .data de cada overlay, conferida em cada releitura (chamar no boot,
// antes de abrir qualquer overlay)
void Ps2Modulos_Assinar(void);

#endif
