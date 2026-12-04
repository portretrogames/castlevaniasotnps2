// SPDX-License-Identifier: MIT
// Tela do PS2 (lado ps2sdk: gsKit/dmaKit, interrupção de VBlank).
// Compilado no alvo psyz_ps2_os (includes do ps2sdk antes; ver ps2_os.c).
//
// Inicialização igual à do port do Tekken 3 (testada no console): NTSC
// entrelaçado 640x448 em FIELD, um buffer só e sem limpar a tela antes de
// desenhar — limpar fazia a TV mostrar faixas pretas no Tekken. Reserva na
// memória do GS a VRAM do PS1 (1 MB) e o cache de texturas do gs_render.c.
// Mostrar: direto da VRAM no GS (gsr_exibir) ou, no desenho por software e
// nos vídeos de 24 bits, como textura CT16 enviada da RAM.
//
// Modos de vídeo do teste na bancada (kit 0.17.0, kit/teste_video.h): só o ELF
// compilado com KIT_TESTE_VIDEO (ps2_compilar.sh) troca o modo; o jogo de
// verdade continua no 480i de 448 linhas. 480p: 640x480 (as 240 linhas do PS1
// dobradas, sem sobra); 16:9: a imagem 4:3 no meio, 480 de largura, com faixas
// pretas (a TV larga estica de volta); 240p e o 480i do teste: 640x240, o
// quadro do PS1 linha por linha (no 480i cada linha aparece nos dois campos).
#include <kernel.h>
#include <dmaKit.h>
#include <gsKit.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <timer.h>
#include <kit/teste_video.h>
#include "gs_render.h"
#include "ps2_interno.h"

#define TELA_W 640 // largura do buffer da tela (FBW 10)
#define TEX_W_MAX 640 // maior largura do PS1 (modo 640)
#define TEX_H_MAX 512 // 480 linhas (entrelaçado) arredondado

static GSGLOBAL* gs;
static int tela_h = 448;      // altura do buffer da tela (gs->Height)
static int img_x, img_w = TELA_W; // onde a imagem vai na largura (16:9: faixas pretas)
static GSTEXTURE tex;
static GSTEXTURE tex24; // vídeos: 24 bits de verdade (CT24), no mesmo lugar do GS
static u16 imagem[TEX_W_MAX * TEX_H_MAX] __attribute__((aligned(128)));
static volatile unsigned int vblanks;
static int vblank_ok; // a interrupção de VBlank foi instalada

static int AoVBlank(int causa) {
    (void)causa;
    vblanks++;
    if (g_Ps2SomThread >= 0) {
        iWakeupThread(g_Ps2SomThread); // ps2_som.c: roda na volta da interrupção
    }
    if (g_Ps2VigiaThread >= 0 && vblanks % 60u == 0) {
        iWakeupThread(g_Ps2VigiaThread); // ps2_vigia.c (sotn_log.elf), ~1 s
    }
    ExitHandler();
    return -1;
}

// Sem a interrupção (AddIntcHandler falhou), conta VBlanks pelo relógio de 64
// bits do barramento (147,456 MHz / 59,94 Hz = 2460064 ciclos por VBlank): o
// VSync esperaria para sempre um contador parado.
int Ps2Tela_TemVBlank(void) { return vblank_ok; }

unsigned int Ps2Tela_VBlanks(void) {
    return vblank_ok ? vblanks : (unsigned int)(GetTimerSystemTime() / 2460064ull);
}

// Onde o PCRTC mostra o buffer nos modos de teste. O gsKit no 480p deixava a
// imagem com metade da largura (PCSX2): os números são os do port do Yu-Gi-Oh
// (gs_gpu.c, screen_for, testados no console): 480p com 1440 pontos por linha
// a partir de 232 e da linha 35; NTSC com 2560 a partir de 652, o quadro de
// 240 linhas subindo as 16 que passam de 224 (a TV cortava embaixo); no 480i
// de campo cada linha do quadro vale duas (MAGV 1, linhas de quadro).
static void AjustarPcrtc(void) {
    uint64_t dx, dy, magh, magv = 0, dh;
    if (gs->Mode == GS_MODE_DTV_480P) {
        magh = 1440u / TELA_W;
        dx = 232u + (1440u - magh * TELA_W) / 2u;
        dy = 35u;
        dh = (uint64_t)tela_h;
    } else {
        magh = 2560u / TELA_W;
        dx = 652u;
        if (gs->Interlace == GS_INTERLACED) {
            dy = 50u - (uint64_t)(tela_h - 224);
            magv = 1u;
            dh = 2u * (uint64_t)tela_h;
        } else {
            dy = 26u - (uint64_t)(tela_h - 224) / 2u;
            dh = (uint64_t)tela_h;
        }
    }
    uint64_t d = dx | (dy << 12) | ((magh - 1u) << 23) | (magv << 27) |
                 ((magh * TELA_W - 1u) << 32) | ((dh - 1u) << 44);
    *(volatile uint64_t*)0x12000080 = d; // DISPLAY1
    *(volatile uint64_t*)0x120000A0 = d; // DISPLAY2
}

int Ps2Tela_Iniciar(const unsigned short* sombra, int usar_gs) {
    if (dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                    D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1u << DMA_CHANNEL_GIF) < 0 ||
        dmaKit_chan_init(DMA_CHANNEL_GIF) < 0) {
        printf("ps2: tela: falha no DMA do GS\n");
        return -1;
    }
    gs = gsKit_init_global();
    if (!gs) {
        printf("ps2: tela: falha no gsKit\n");
        return -1;
    }
    int video = 0, larga = 0, entrelacado = 0;
    const int teste = kit_teste_video(&video, &larga, &entrelacado);
    gs->Mode = GS_MODE_NTSC;
    gs->Interlace = GS_INTERLACED;
    gs->Field = GS_FIELD;
    if (teste && video) { // 480p
        gs->Mode = GS_MODE_DTV_480P;
        gs->Interlace = GS_NONINTERLACED;
        gs->Field = GS_FRAME;
        tela_h = 480;
        if (larga) {
            img_w = TELA_W * 3 / 4;
            img_x = (TELA_W - img_w) / 2;
        }
    } else if (teste) { // 240p, ou o 480i com o quadro do 240p
        if (!entrelacado) {
            gs->Interlace = GS_NONINTERLACED;
            gs->Field = GS_FRAME;
        }
        tela_h = 240;
    }
    gs->Width = TELA_W;
    gs->Height = tela_h;
    gs->PSM = GS_PSM_CT32;
    gs->DoubleBuffering = GS_SETTING_OFF;
    gs->ZBuffering = GS_SETTING_OFF;
    gsKit_init_screen(gs);
    gsKit_mode_switch(gs, GS_ONESHOT);
    if (teste) {
        AjustarPcrtc(); // o 480i normal fica como o gsKit põe (testado no console)
    }

    memset(&tex, 0, sizeof(tex));
    tex.PSM = GS_PSM_CT16;
    tex.Filter = GS_FILTER_NEAREST;
    tex.Mem = (u32*)imagem;
    tex.Vram = gsKit_vram_alloc(gs, gsKit_texture_size(TEX_W_MAX, TEX_H_MAX, GS_PSM_CT16),
                                GSKIT_ALLOC_USERBUFFER);
    if (tex.Vram == GSKIT_ALLOC_ERROR) {
        printf("ps2: tela: memória do GS insuficiente para a textura\n");
        return -1;
    }
    tex24 = tex;
    tex24.PSM = GS_PSM_CT24;
    // VRAM do PS1 (1 MB, alinhada a página de 8 KB) + cache de texturas de
    // 4/8 bits (fatias de 64 KB) para o gs_render, como no Tekken (video_gs.c)
    uint32_t a = usar_gs ? gsKit_vram_alloc(gs, 1024u * 1024u + 8192u, GSKIT_ALLOC_USERBUFFER)
                         : GSKIT_ALLOC_ERROR;
    if (!usar_gs) {
        printf("ps2: tela: desenho por software pedido (PS2_SOFTWARE)\n");
    } else if (a == GSKIT_ALLOC_ERROR) {
        printf("ps2: tela: sem memória do GS para a VRAM do PS1 (desenho por software)\n");
    } else {
        uint32_t vram_ini = (a + 8191u) & ~8191u, cache_ini = 0;
        unsigned fatias = 0;
        while (fatias < 40u && gs->CurrentPointer + 65536u <= 4u * 1024u * 1024u) {
            uint32_t f = gsKit_vram_alloc(gs, 65536u, GSKIT_ALLOC_USERBUFFER);
            if (f == GSKIT_ALLOC_ERROR) {
                break;
            }
            // o gs_render supõe fatias contíguas a partir da 1ª
            if (fatias && f != cache_ini + fatias * 65536u) {
                printf("ps2: tela: fatia do cache fora de sequência, parando em %u\n", fatias);
                break;
            }
            if (!fatias) {
                cache_ini = f;
            }
            fatias++;
        }
        if (fatias >= 8u) {
            gsr_definir_sombra(sombra);
            gsr_init(vram_ini, cache_ini, fatias);
        } else {
            printf("ps2: tela: cache de texturas pequeno demais (%u), desenho por software\n",
                   fatias);
        }
    }
    if (AddIntcHandler(INTC_VBLANK_S, AoVBlank, 0) >= 0) {
        EnableIntc(INTC_VBLANK_S);
        vblank_ok = 1;
    } else {
        printf("ps2: tela: sem interrupção de VBlank, usando o relógio do EE\n");
    }
    gsKit_clear(gs, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
    gsKit_queue_exec(gs);
    dmaKit_wait_fast();
    gsr_estado_perdido();
#ifdef KIT_TESTE_VIDEO
    printf("ps2: tela: modo de teste %s (kit/teste_video.h)\n", kit_teste_video_nome(KIT_TESTE_VIDEO));
#endif
    printf("ps2: tela: GS %dx%d %s, imagem %d+%d, textura CT16\n", TELA_W, tela_h,
           gs->Mode == GS_MODE_DTV_480P ? "480p"
           : gs->Interlace == GS_INTERLACED ? "NTSC entrelaçado" : "NTSC 240p",
           img_x, img_w);
    return 0;
}

// 24 bits para a textura CT24 (o GS recebe 3 bytes por pixel): só as linhas,
// sem converter. Linha que dá a volta nos 2048 bytes da VRAM: byte a byte.
static void Copiar24(const u16* vram, int x, int y, int w, int h) {
    u8* dst = (u8*)imagem;
    unsigned ini = ((unsigned)x * 2) & 2047, tam = (unsigned)w * 3;
    for (int j = 0; j < h; j++, dst += tam) {
        const u8* b = (const u8*)(vram + ((y + j) & 511) * 1024);
        if (ini + tam <= 2048) {
            memcpy(dst, b + ini, tam);
        } else {
            for (unsigned i = 0; i < tam; i++) {
                dst[i] = b[(ini + i) & 2047];
            }
        }
    }
}

// Copia o retângulo da VRAM (dá a volta em 1024x512 como no PS1) para a
// imagem contígua. 24 bits (só se não couber em CT24, ver Ps2Tela_Mostrar):
// cada linha tem w*3 bytes a partir de x*2; vira 15 bits.
static void Copiar(const u16* vram, int x, int y, int w, int h, int cor24) {
    x &= 1023;
    y &= 511;
    for (int j = 0; j < h; j++) {
        const u16* linha = vram + ((y + j) & 511) * 1024;
        u16* dst = imagem + j * w;
        if (!cor24) {
            if (x + w <= 1024) {
                memcpy(dst, linha + x, (size_t)w * 2);
            } else {
                for (int i = 0; i < w; i++) {
                    dst[i] = linha[(x + i) & 1023];
                }
            }
        } else {
            const u8* b = (const u8*)linha;
            for (int i = 0; i < w; i++) {
                unsigned o = ((unsigned)x * 2 + (unsigned)i * 3) & 2047;
                unsigned r = b[o], g = b[(o + 1) & 2047], bl = b[(o + 2) & 2047];
                dst[i] = (u16)((r >> 3) | ((g >> 3) << 5) | ((bl >> 3) << 10));
            }
        }
    }
}

void Ps2Tela_Mostrar(const unsigned short* vram, int x, int y, int w, int h, int cor24) {
    if (!gs) {
        return;
    }
    if (g_gsr_ativo) {
        gsr_flush(); // o que o gs_render tem na fila vai antes do gsKit
        dmaKit_wait(DMA_CHANNEL_GIF, 0);
    }
    if (!vram || w <= 0 || h <= 0) {
        gsKit_clear(gs, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
        gsKit_queue_exec(gs);
        dmaKit_wait_fast();
        gsr_estado_perdido();
        return;
    }
    if (w > TEX_W_MAX) {
        w = TEX_W_MAX;
    }
    if (h > TEX_H_MAX) {
        h = TEX_H_MAX;
    }
    GSTEXTURE* t = &tex;
    // vídeos (24 bits): CT24 se couber na área da textura (4 bytes por pixel
    // no GS, em páginas de 64x32); senão, convertido para 15 bits
    unsigned w64 = ((unsigned)w + 63) & ~63u, h32 = ((unsigned)h + 31) & ~31u;
    if (cor24 && w64 * h32 * 4u <= (unsigned)TEX_W_MAX * TEX_H_MAX * 2u) {
        t = &tex24;
        x &= 1023;
        y &= 511;
        Copiar24(vram, x, y, w, h);
    } else {
        Copiar(vram, x, y, w, h, cor24);
    }
    t->Width = (u32)w;
    t->Height = (u32)h;
    t->TBW = (u32)((w + 63) / 64);
    FlushCache(0); // a imagem sai da RAM por DMA
    gsKit_texture_upload(gs, t);
    // amostra no centro de cada pixel (igual ao Tekken: meio texel de ajuste)
    float mu = 0.5f * (float)w / (float)img_w;
    float mv = 0.5f * (float)h / (float)tela_h;
    gsKit_prim_sprite_texture(gs, t, (float)img_x, 0.0f, mu, mv, (float)(img_x + img_w),
                              (float)tela_h, (float)w + mu, (float)h + mv, 0,
                              GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
    gsKit_queue_exec(gs);
    dmaKit_wait_fast();
    gsr_estado_perdido(); // o gsKit mexeu nos registradores do GS
}

// Quadro 320x224 para as telas do kit desenharem sem alocar nada no meio do
// jogo (revisão: um memalign de 280 KB podia falhar com o heap picado). É o
// buffer da textura: o Ps2Tela_MostrarRgb converte no lugar (cada pixel é
// lido antes de ser escrito, no mesmo índice).
uint32_t* Ps2Tela_QuadroRgb(void) { return (uint32_t*)imagem; }

// Telas do kit (abertura, AJUSTES): quadro 0x00RRGGBB feito pela CPU, com o
// brilho 0..128, esticado na tela inteira. Vai como textura CT32 no lugar da
// textura de 16 bits (cabe: 320x224x4 < 640x512x2), sem perder cor.
void Ps2Tela_MostrarRgb(const uint32_t* q, int w, int h, int brilho) {
    // no GS a textura CT32 ocupa páginas de 64x32: confere o tamanho arredondado
    // (cabe na área da textura de 16 bits, que tem o tamanho de 'imagem')
    if (!gs || !q || w <= 0 || h <= 0 || w > TEX_W_MAX || h > TEX_H_MAX ||
        (size_t)((w + 63) & ~63) * (size_t)((h + 31) & ~31) * 4u > sizeof(imagem)) {
        return;
    }
    if (g_gsr_ativo) {
        gsr_flush();
        dmaKit_wait(DMA_CHANNEL_GIF, 0);
    }
    unsigned b = brilho < 0 ? 0u : brilho > 128 ? 128u : (unsigned)brilho;
    u32* d = (u32*)imagem;
    for (int i = 0; i < w * h; i++) {
        uint32_t c = q[i];
        unsigned r = (c >> 16) & 255u, g = (c >> 8) & 255u, bl = c & 255u;
        if (b < 128u) {
            r = r * b >> 7;
            g = g * b >> 7;
            bl = bl * b >> 7;
        }
        d[i] = r | (g << 8) | (bl << 16) | 0x80000000u; // CT32 do GS: R no byte baixo
    }
    GSTEXTURE t32 = tex;
    t32.PSM = GS_PSM_CT32;
    t32.Width = (u32)w;
    t32.Height = (u32)h;
    t32.TBW = (u32)((w + 63) / 64);
    FlushCache(0);
    gsKit_texture_upload(gs, &t32);
    float mu = 0.5f * (float)w / (float)img_w;
    float mv = 0.5f * (float)h / (float)tela_h;
    gsKit_prim_sprite_texture(gs, &t32, (float)img_x, 0.0f, mu, mv, (float)(img_x + img_w),
                              (float)tela_h,
                              (float)w + mu, (float)h + mv, 0,
                              GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
    gsKit_queue_exec(gs);
    dmaKit_wait_fast();
    gsr_estado_perdido();
}

// Desenho no GS: copia a área mostrada da VRAM do PS1 (na memória do GS) para
// a tela, sem passar pela RAM.
void Ps2Tela_MostrarGs(int x, int y, int w, int h) {
    if (!gs || !g_gsr_ativo) {
        return;
    }
    gsr_exibir(gs->ScreenBuffer[0], TELA_W / 64u, gs->PSM, (unsigned)img_x, (unsigned)img_w,
               (unsigned)gs->Height,
               (unsigned)x, (unsigned)y, (unsigned)w, (unsigned)h);
}
