// SPDX-License-Identifier: MIT
// Globais internas do backend PS2 compartilhadas entre arquivos. Só C puro:
// é incluído tanto pelos arquivos com headers do PsyZ quanto pelos com headers
// do ps2sdk (ps2_os.c, ps2_main.c).
#ifndef PS2_INTERNO_H
#define PS2_INTERNO_H

#define PS2_CAMINHO_MAX 256

// ps2_gpu_nulo.c: VBlanks contados desde o boot (o controle automático usa)
extern unsigned int g_Ps2QuadrosTotal;

// ps2_modulos.c: caminho do ELF, para reler o .data dos overlays ao reabrir.
// Preenchido pelo ps2_main.c depois do chdir (ajusta caminho relativo).
extern char g_Ps2CaminhoElf[PS2_CAMINHO_MAX];

#endif
