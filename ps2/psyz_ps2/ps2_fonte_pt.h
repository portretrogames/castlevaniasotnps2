// SPDX-License-Identifier: MIT
// Letras acentuadas na fonte 8x8 (ps2_fonte_pt.c, docs/TRADUCAO.md).
#ifndef PS2_FONTE_PT_H
#define PS2_FONTE_PT_H
#include <stdint.h>
int Ps2FontePt_EhAFonte(int x, int y, int w, int h); // retângulo da fonte 8x8?
int Ps2FontePt_Aplicar(uint16_t* vram); // 1 = trocou; 0 = não é a fonte esperada
#endif
