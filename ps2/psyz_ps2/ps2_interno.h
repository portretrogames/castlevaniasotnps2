// SPDX-License-Identifier: MIT
// Globais internas do backend PS2 compartilhadas entre arquivos. Só C puro:
// é incluído tanto pelos arquivos com headers do PsyZ quanto pelos com headers
// do ps2sdk (ps2_os.c, ps2_main.c).
#ifndef PS2_INTERNO_H
#define PS2_INTERNO_H

#define PS2_CAMINHO_MAX 256

// ps2_gpu.c: VSyncs do jogo desde o boot (o controle automático usa)
extern unsigned int g_Ps2QuadrosTotal;

// ps2_tela.c (gsKit): tela do PS2 e VBlank de verdade
// sombra: VRAM do PS1 na RAM (fonte das texturas de 4/8 bits do gs_render)
// usar_gs 0: só a tela (desenho por software); 1: também a VRAM no GS
int Ps2Tela_Iniciar(const unsigned short* sombra, int usar_gs); // 0 = ok
unsigned int Ps2Tela_VBlanks(void); // VBlanks desde Ps2Tela_Iniciar
// mostra o retângulo (x, y, w, h) da VRAM do PS1 (1024x512, 16 bits) na tela
// inteira; vram NULL = tela preta. cor24: a área é de 24 bits (vídeos)
void Ps2Tela_Mostrar(const unsigned short* vram, int x, int y, int w, int h,
                     int cor24);
// mostra direto da VRAM do PS1 guardada no GS (desenho pelo gs_render)
void Ps2Tela_MostrarGs(int x, int y, int w, int h);

// ps2_modulos.c: caminho do ELF, para reler o .data dos overlays ao reabrir.
// Preenchido pelo ps2_main.c depois do chdir (ajusta caminho relativo).
extern char g_Ps2CaminhoElf[PS2_CAMINHO_MAX];

#endif
