// SPDX-License-Identifier: MIT
// jogo_psyz.h — o que a camada psyz/ do kit (kit/psyz, 0.34.0) chama e o port
// do SOTN fornece. Incluído no fim do kit/psyz/psyz_ps2.h; não incluir direto
// (use "ps2_interno.h" ou "psyz_ps2.h"). Só C puro (vale também para os
// arquivos compilados com os headers do ps2sdk).
#ifndef JOGO_PSYZ_H
#define JOGO_PSYZ_H

#include <stddef.h>
#include <stdint.h>
#include "ps2_fonte_pt.h"   // ps2_gpu.c: letras acentuadas na fonte 8x8
#include "ps2_imagens_pt.h" // ps2_gpu.c: imagens com texto em português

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

// ps2_main.c: 1 = pular a abertura (build de teste com AUTO_START/ESTAGIO)
extern int g_Ps2SemAbertura;
// ps2_main.c: "V115" (ou "V115+", "sem versão"), para as telas
const char* Ps2_VersaoCurta(void);
// ps2_main.c: grava o log no pendrive na hora (só no sotn_log.elf; senão nada)
void Ps2_LogAgora(void);
// ps2_main.c: rodando de dentro da ISO do criador comum (o ELF é
// cdrom0:\SOTN_000.01;1), os arquivos do jogo estão na raiz do disco com o
// nome ISO9660: "cdrom0:\disk1.bin" -> "cdrom0:\DISK1.BIN;1". Outros caminhos
// (mass:, host:, relativos) ficam como estão. 0 = não coube em 'tam'.
int Ps2_CaminhoCd(char* caminho, size_t tam);
// ELF sem compressão que vai ao lado do sotn.elf comprimido (ps2-packer):
// os segmentos do comprimido não têm os overlays para reler (ps2_modulos.c)
#define PS2_ELF_DADOS "sotn_dados.elf"

// ps2_vigia.c (só no sotn_log.elf): grava a cada ~1 s onde cada thread está
// num arquivo à parte. Os passos são textos fixos (literais), sem cópia.
void Ps2Vigia_Iniciar(const char* arquivo);
extern volatile int g_Ps2VigiaThread;      // -1 = sem vigia (o VBlank acorda)
extern const char* volatile g_Ps2Passo;    // thread do jogo
extern const char* volatile g_Ps2PassoSom; // thread de som
extern const char* volatile g_Ps2PassoXa;  // thread da música
extern volatile unsigned g_Ps2SomVoltas;   // voltas da thread de som
// ps2_excecao.c (sotn_log.elf): exceção do EE vai para o log (causa, EPC...)
void Ps2Excecao_Instalar(void);
void Ps2Excecao_Texto(char* s, unsigned n); // "-" ou causa/EPC/... (vigia)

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

#endif
