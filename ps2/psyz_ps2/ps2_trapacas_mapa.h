// SPDX-License-Identifier: MIT
// Tabela endereço do PS1 -> variável do port (trapaças GameShark no port
// nativo). Gerada no build por ps2/ferramentas/trapacas_mapa.py
// (trapacas_mapa.c na pasta do build), em ordem de endereço.
#ifndef PS2_TRAPACAS_MAPA_H
#define PS2_TRAPACAS_MAPA_H
#include <stdint.h>

typedef struct {
    uint32_t ps1;         // endereço na RAM do PS1, 0 a 0x1FFFFF (como no código)
    uint32_t tam;         // bytes, nunca maior que a variável do PS2
    unsigned char* var;   // a variável no port
} Ps2MapaTrapaca;

extern const Ps2MapaTrapaca g_Ps2MapaTrapacas[];
extern const unsigned g_Ps2MapaTrapacasN;

#endif
