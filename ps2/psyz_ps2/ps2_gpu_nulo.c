// SPDX-License-Identifier: MIT
// Backend PS2 do PsyZ, etapa 2: vídeo "vazio".
//
// Nada aparece na tela ainda. O que este arquivo faz:
//  - guarda a VRAM do PS1 (1024x512, 16 bits = 1 MB) na RAM do EE, com
//    LoadImage/StoreImage/MoveImage/ClearImage de verdade: o jogo lê a VRAM de
//    volta (StoreImage) e precisa achar o que gravou;
//  - mede cada primitiva (Draw_PushPrim devolve quantas palavras ela ocupa,
//    como o PSP e o SDL3) e conta, para o log;
//  - VSync a 60 Hz pelo relógio do EE (Psyz_OsNowUs);
//  - a cada ~2 s escreve uma linha "quadro:" no log (quadros, primitivas,
//    transferências), que mostra se o jogo anda.
// O desenho de verdade (GS) entra no lugar deste arquivo na etapa 3.
#include <psyz.h>
#include <psyz/log.h>
#include <psyz/video.h>
#include <libgpu.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"     // psyz/src/draw.h
#include "psyz/os.h"  // psyz/src/psyz/os.h
#include "ps2_interno.h"

#define VRAM_W 1024
#define VRAM_H 512
#define QUADRO_US 16683 // NTSC: 1/59,94 s

static u16 vram[VRAM_W * VRAM_H] __attribute__((aligned(64)));
static bool iniciado;
static uint32_t vsync_anterior_us;
static uint32_t log_anterior_us;
static unsigned int vcount;
static PsyzVsyncMode vsync_mode = PSYZ_VSYNC_AUTO;
static PsyzDitherMode dither_mode = PSYZ_DITHER_AUTO;
static PsyzAspectMode aspect_mode = PSYZ_ASPECT_DISPLAY;
static PsyzAnchor anchor = PSYZ_ANCHOR_CENTER;

// contadores do log (zerados a cada linha)
static struct {
    unsigned quadros, prims, palavras, carrega, le, copia, limpa, desconhecidas;
    uint32_t quadro_max_us;
} conta;
unsigned int g_Ps2QuadrosTotal; // ps2_interno.h (controle automático em ps2_resto.c)

bool InitPlatform(void) {
    if (iniciado) {
        return true;
    }
    memset(vram, 0, sizeof(vram));
    vsync_anterior_us = log_anterior_us = Psyz_OsNowUs();
    iniciado = true;
    INFOF("ps2: vídeo vazio (etapa 2), VRAM do PS1 na RAM do EE");
    return true;
}

// ---- VRAM --------------------------------------------------------------
// As coordenadas dão a volta na VRAM como no PS1 (x & 1023, y & 511).
static inline u16* Pixel(int x, int y) {
    return &vram[(y & (VRAM_H - 1)) * VRAM_W + (x & (VRAM_W - 1))];
}

void Draw_LoadImage(RECT* r, u_long* p) {
    const u16* src = (const u16*)p;
    conta.carrega++;
    for (int y = 0; y < r->h; y++) {
        for (int x = 0; x < r->w; x++) {
            *Pixel(r->x + x, r->y + y) = *src++;
        }
    }
}

void Draw_StoreImage(RECT* r, u_long* p) {
    u16* dst = (u16*)p;
    conta.le++;
    for (int y = 0; y < r->h; y++) {
        for (int x = 0; x < r->w; x++) {
            *dst++ = *Pixel(r->x + x, r->y + y);
        }
    }
}

void Draw_MoveImage(RECT* r, unsigned int x, unsigned int y) {
    // linha a linha por um buffer: origem e destino podem se sobrepor
    static u16 linha[VRAM_W];
    conta.copia++;
    int w = r->w > VRAM_W ? VRAM_W : r->w;
    int h = r->h > VRAM_H ? VRAM_H : r->h;
    // destino abaixo da origem e sobreposto: copia de baixo para cima, senão
    // as primeiras linhas copiadas apagam origem que ainda vai ser lida
    int desce = (int)((y - (unsigned)r->y) & (VRAM_H - 1));
    int de_baixo = desce > 0 && desce < h;
    if (de_baixo && VRAM_H - desce < h) {
        // a VRAM dá a volta (y & 511): sobrepõe nos dois sentidos e nenhuma
        // ordem serve. Só com retângulos de mais de meia VRAM de altura.
        u16* tmp = malloc((size_t)w * h * sizeof(u16));
        if (tmp) {
            for (int j = 0; j < h; j++) {
                for (int i = 0; i < w; i++) {
                    tmp[j * w + i] = *Pixel(r->x + i, r->y + j);
                }
            }
            for (int j = 0; j < h; j++) {
                for (int i = 0; i < w; i++) {
                    *Pixel(x + i, y + j) = tmp[j * w + i];
                }
            }
            free(tmp);
            return;
        }
        LOG_ONCE("MoveImage: sem memória para a cópia, resultado aproximado");
    }
    for (int k = 0; k < h; k++) {
        int j = de_baixo ? h - 1 - k : k;
        for (int i = 0; i < w; i++) {
            linha[i] = *Pixel(r->x + i, r->y + j);
        }
        for (int i = 0; i < w; i++) {
            *Pixel(x + i, y + j) = linha[i];
        }
    }
}

void Draw_ClearImage(RECT* r, u_char cr, u_char cg, u_char cb) {
    u16 c = (u16)((cr >> 3) | ((cg >> 3) << 5) | ((cb >> 3) << 10));
    conta.limpa++;
    for (int y = 0; y < r->h; y++) {
        for (int x = 0; x < r->w; x++) {
            *Pixel(r->x + x, r->y + y) = c;
        }
    }
}

// ---- primitivas (só medidas) -------------------------------------------
// Tamanho em palavras de 32 bits de cada comando GP0, contando a 1ª palavra.
static int TamanhoPrim(const u_long* p, int max_len) {
    int code = (int)(p[0] >> 24) & 0xFF;
    int n;
    if ((code & 0xE0) == 0x20) { // polígono
        int vert = (code & 0x08) ? 4 : 3;
        int tex = (code & 0x04) ? 1 : 0;
        int gour = (code & 0x10) ? 1 : 0;
        n = 1 + vert * (1 + tex) + gour * (vert - 1);
    } else if ((code & 0xE0) == 0x40) { // linha
        int gour = (code & 0x10) ? 1 : 0;
        if (!(code & 0x08)) {
            n = gour ? 4 : 3;
        } else {
            // polilinha: 2 vértices obrigatórios, depois até a terminadora
            // 0x5xxx5xxx. Sem Gouraud: [cor+cmd] v0 v1 [v2...] -> testa do
            // índice 3 em diante. Com Gouraud: [c0+cmd] v0 c1 v1 [c2 v2...] ->
            // a terminadora fica no lugar de uma cor (índices 4, 6, ...)
            int passo = gour ? 2 : 1;
            n = gour ? 4 : 3;
            while (n < max_len && (p[n] & 0xF000F000) != 0x50005000) {
                n += passo;
            }
            n++; // a terminadora
        }
    } else if ((code & 0xE0) == 0x60) { // retângulo
        int tex = (code & 0x04) ? 1 : 0;
        int var = ((code >> 3) & 3) == 0 ? 1 : 0; // tamanho variável: +1 (w,h)
        n = 2 + tex + var;
    } else {
        conta.desconhecidas++;
        LOG_ONCE("comando GP0 %02X fora do esperado", code);
        n = 1;
    }
    return n < max_len ? n : max_len;
}

int Draw_PushPrim(u_long* packets, int max_len) {
    if (!iniciado) {
        InitPlatform();
    }
    int n = TamanhoPrim(packets, max_len);
    conta.prims++;
    conta.palavras += n;
    return n;
}

int Draw_ExequeSync(void) { return 0; }
void Draw_Reset(void) {}
void Draw_ResetBuffer(void) {}
void Draw_FlushBuffer(void) {}
void Draw_DisplayEnable(unsigned int on) { (void)on; }
void Draw_DisplayArea(unsigned int x, unsigned int y) { (void)x; (void)y; }
void Draw_DisplayHorizontalRange(unsigned int a, unsigned int b) { (void)a; (void)b; }
void Draw_DisplayVerticalRange(unsigned int a, unsigned int b) { (void)a; (void)b; }
void Draw_SetDisplayMode(DisplayMode* m) { (void)m; }
void Draw_SetTexpageMode(ParamDrawTexpageMode* p) { (void)p; }
void Draw_SetTextureWindow(unsigned int a, unsigned int b, unsigned int c, unsigned int d) {
    (void)a; (void)b; (void)c; (void)d;
}
void Draw_SetAreaStart(int x, int y) { (void)x; (void)y; }
void Draw_SetAreaEnd(int x, int y) { (void)x; (void)y; }
void Draw_SetOffset(int x, int y) { (void)x; (void)y; }
void Draw_SetMask(int a, int b) { (void)a; (void)b; }
void Draw_PutDispEnv(DISPENV* d) { (void)d; }
int Draw_SetHorizontalGrid(unsigned int s, unsigned int t) {
    return (s && t && s == t) ? 0 : -1;
}

// ---- VSync e log ---------------------------------------------------------
static void LogQuadro(uint32_t agora) {
    if (agora - log_anterior_us < 2000000) {
        return;
    }
    uint32_t dt = agora - log_anterior_us;
    INFOF("quadro: total=%u em2s=%u (%u.%u/s) max=%uus prims=%u palavras=%u "
          "vram: carrega=%u le=%u copia=%u limpa=%u gp0_estranhos=%u",
          g_Ps2QuadrosTotal, conta.quadros,
          (unsigned)((conta.quadros * 1000000ull) / dt),
          (unsigned)(((conta.quadros * 10000000ull) / dt) % 10),
          (unsigned)conta.quadro_max_us, conta.prims, conta.palavras,
          conta.carrega, conta.le, conta.copia, conta.limpa,
          conta.desconhecidas);
    memset(&conta, 0, sizeof(conta));
    log_anterior_us = agora;
}

int Psyz_VideoVSync(int mode) {
    if (!iniciado) {
        InitPlatform();
    }
    uint32_t agora = Psyz_OsNowUs();
    if (mode < 0) {
        return (int)vcount; // VSync(-1): VBlanks desde o boot
    }
    // como no PSP: uma linha de vídeo ~ 64 us
    int linhas = (int)(((agora - vsync_anterior_us) >> 6) & 0xFFFF);
    if (mode == 1) {
        return linhas;
    }
    int n = mode > 1 ? mode : 1;
    uint32_t gasto = agora - vsync_anterior_us;
    if (gasto > conta.quadro_max_us) {
        conta.quadro_max_us = gasto;
    }
    if (vsync_mode != PSYZ_VSYNC_LIMITLESS) {
        // espera o próximo VBlank "de relógio"; se já passou, não espera
        uint32_t alvo = vsync_anterior_us + (uint32_t)n * QUADRO_US;
        while ((int32_t)(Psyz_OsNowUs() - alvo) < 0) {
        }
        agora = Psyz_OsNowUs();
        // atrasou mais de 1 quadro: não tenta recuperar o atraso
        vsync_anterior_us = (int32_t)(agora - alvo) > QUADRO_US ? agora : alvo;
    } else {
        vsync_anterior_us = agora;
    }
    vcount += n;
    conta.quadros++;
    g_Ps2QuadrosTotal++;
    LogQuadro(agora);
    return linhas;
}

int Psyz_VideoSetVsyncMode(PsyzVsyncMode m) { vsync_mode = m; return 0; }
PsyzVsyncMode Psyz_VideoGetVsyncMode(void) { return vsync_mode; }
int Psyz_VideoSetDitheringMode(PsyzDitherMode m) { dither_mode = m; return 0; }
PsyzDitherMode Psyz_VideoGetDitheringMode(void) { return dither_mode; }
int Psyz_VideoSetAspectMode(PsyzAspectMode m) { aspect_mode = m; return 0; }
PsyzAspectMode Psyz_VideoGetAspectMode(void) { return aspect_mode; }
PsyzSize Psyz_VideoGetDisplaySize(void) { return (PsyzSize){640, 448}; }
int Psyz_VideoSimulateDisplay(PsyzSize s) { return (s.w == 0 && s.h == 0) ? 0 : -1; }
int Psyz_VideoSetResolution(PsyzSize s) { (void)s; return -1; }
int Psyz_VideoSetAnchor(PsyzAnchor a) { anchor = a; return 0; }
PsyzAnchor Psyz_VideoGetAnchor(void) { return anchor; }
PsyzRect Psyz_VideoGetDrawArea(void) { return (PsyzRect){0, 0, 640, 448}; }
int Psyz_VideoSetInternalResolution(unsigned m) { return m <= 1 ? 0 : -1; }
unsigned Psyz_VideoGetInternalResolution(void) { return 1; }

int Psyz_VideoStats(PsyzVideoStats* s) {
    if (!s) {
        return -1;
    }
    memset(s, 0, sizeof(*s));
    s->target_frame_time_us = QUADRO_US;
    s->total_frames = g_Ps2QuadrosTotal;
    s->using_driver_vsync = 0;
    return 0;
}

unsigned char* Psyz_VideoAllocCapturedFrame(int* w, int* h) {
    (void)w; (void)h;
    return NULL;
}
unsigned char* Psyz_VideoAllocVramDump(int* w, int* h) {
    (void)w; (void)h;
    return NULL;
}
