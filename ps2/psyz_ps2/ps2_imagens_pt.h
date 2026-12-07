// SPDX-License-Identifier: MIT
// Imagens com texto em português (ps2_imagens_pt.c, docs/TRADUCAO.md).
#ifndef PS2_IMAGENS_PT_H
#define PS2_IMAGENS_PT_H
#include <stdint.h>
// Depois de um LoadImage no retângulo (x, y, w, h): troca as imagens que ele
// completou. Devolve quantas trocou e, se trocou, a área mexida (s*).
int Ps2ImagensPt_Aplicar(uint16_t* vram, int x, int y, int w, int h, int* sx,
                         int* sy, int* sw, int* sh);
int Ps2ImagensPt_Total(void); // 0 = build sem a tradução das imagens
#endif
