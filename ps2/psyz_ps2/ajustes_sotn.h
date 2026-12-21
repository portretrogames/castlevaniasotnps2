// SPDX-License-Identifier: MIT
// As telas novas do SOTN (ajustes_sotn.c): as do port do Yu-Gi-Oh FM e do Tekken 3 (modelo do kit 0.36.0),
// com a arte do SOTN lida do disco (tema_sotn.h). Quadro de 320 x 240 pontos, 0xRRGGBB. Os nomes levam
// "ta_"/"TA_" para não bater com os do kit/ajustes.h (a tela de erro, sem disco, continua a do kit).
#ifndef SOTN_PS2_AJUSTES_SOTN_H
#define SOTN_PS2_AJUSTES_SOTN_H
#include <stdint.h>
#include "tema_sotn.h"

#define TA_W 320
#define TA_H 240

enum { TA_VIDEO_240P = 0, TA_VIDEO_480P = 1 };
enum { TA_VIDEO, TA_TELA, TA_IDIOMA, TA_TRAPACAS, TA_JOGAR, TA_LINHAS };

typedef struct {
    int linha;            // TA_* marcada
    int video, tela;      // 0/1: 240p/480p, 4:3/16:9
    int idioma;           // 0 português, 1 English (as telas do port)
    int segundos;         // contagem para começar sozinho; -1 sem contagem
    const char* aviso;    // em laranja, por exemplo "A TV não mostrou o 480p"
    const char* situacao; // em cinza: onde ficam os ajustes
    int trapacas;         // quantas ligadas
} TaAjustes;

// Uma linha da lista de trapaças.
typedef struct {
    const char* nome;
    int ligada, valida;
} TaTrapaca;

// NULL: sem o disco, o fundo escuro e a fonte 8x8 do PS2SDK (msx).
void ta_tema(const TemaSotn* t);
int ta_com_tema(void);
void ta_titulo(uint32_t* q, const unsigned char* msx, const char* versao, int frame);
// qr: n linhas de n caracteres '0'/'1', cada uma seguida de um '\0' (kit/intro_qr.h).
void ta_apoio(uint32_t* q, const unsigned char* msx, int frame, int pode_seguir, const char* qr, int n);
void ta_desenha(uint32_t* q, const unsigned char* msx, const TaAjustes* a, int frame);
// lugar: de onde veio a lista; no_jogo: aberta no meio do jogo (O volta ao jogo)
void ta_trapacas(uint32_t* q, const unsigned char* msx, const TaTrapaca* t, int n, int cursor, const char* lugar,
                 int no_jogo, int idioma, int frame);
void ta_confirma(uint32_t* q, const unsigned char* msx, int video, int idioma, int segundos, int frame);

#endif
