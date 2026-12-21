// SPDX-License-Identifier: MIT
// As telas novas do SOTN (21/12/2026): o mesmo layout e o mesmo jeito de usar das telas do port do Yu-Gi-Oh FM
// e do Tekken 3 (modelo do kit 0.36.0), com a arte do próprio SOTN lida do disco (tema_sotn.c): a pedra com o
// rosto em relevo da tela título no fundo e nas molduras, o logo no título e a fonte 8x8 dos menus do jogo
// (com os acentos do ps2_fonte_pt.c). As janelas no azul-noite e o cursor vermelho dos menus do jogo.
// Sem o disco (tema NULL): fundo escuro e a fonte 8x8 do PS2SDK.
#include "ajustes_sotn.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define W TA_W
#define H TA_H
#define OY 8 // o layout é de 224 linhas: centrado nas 240

static uint32_t* px;
static const unsigned char* msx;
static const TemaSotn* tema;
static int idioma; // das telas: 0 português, 1 inglês

#define T(pt, en) (idioma ? (en) : (pt))

enum {
    OURO = 0xE8C878, PERGAMINHO = 0xE8DCC0, CINZA = 0x9890A8, BRANCO = 0xFFFFFF, LARANJA = 0xFF9A4A,
    BORDA = 0x404880, VERMELHO = 0xC01828
};

static void fill(int x, int y, int w, int h, uint32_t c) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < W; i++) px[j * W + i] = c;
}

// Pinta por cima com transparência (a = 0..256).
static void mistura(int x, int y, int w, int h, uint32_t rgb, int a) {
    const uint32_t ra = 256u - (uint32_t)a, rb = ((rgb & 0xFF00FFu) * (uint32_t)a) >> 8 & 0xFF00FFu,
                   g = ((rgb & 0xFF00u) * (uint32_t)a) >> 8 & 0xFF00u;
    for (int j = y < 0 ? 0 : y; j < y + h && j < H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < W; i++) {
            uint32_t c = px[j * W + i];
            px[j * W + i] =
                ((((c & 0xFF00FFu) * ra) >> 8 & 0xFF00FFu) + rb) | ((((c & 0xFF00u) * ra) >> 8 & 0xFF00u) + g);
        }
}

static void contorno(int x, int y, int w, int h, int b, uint32_t c) {
    fill(x, y, w, b, c), fill(x, y + h - b, w, b, c);
    fill(x, y, b, h, c), fill(x + w - b, y, b, h, c);
}

// ---- texto: a fonte 8x8 do jogo (larguras pela tinta) ou, sem o disco, a do PS2SDK ----

// A célula do SOTN para o próximo caractere (UTF-8): ASCII a partir do espaço; os acentos nas células
// 0xB1..0xCB (as do ps2_fonte_pt.c, na mesma ordem); 0 = espaço.
static int celula(const char** p) {
    static const unsigned char kAcento[][2] = {
        {0xA1, 0xB1}, {0xA0, 0xB2}, {0xA2, 0xB3}, {0xA3, 0xB4}, {0xA9, 0xB5}, {0xAA, 0xB6}, {0xAD, 0xB7},
        {0xB3, 0xB8}, {0xB4, 0xB9}, {0xB5, 0xBA}, {0xBA, 0xBB}, {0xA7, 0xBC}, {0xBC, 0xBD}, {0x81, 0xBE},
        {0x80, 0xBF}, {0x82, 0xC0}, {0x83, 0xC1}, {0x89, 0xC2}, {0x8A, 0xC3}, {0x8D, 0xC4}, {0x93, 0xC5},
        {0x94, 0xC6}, {0x95, 0xC7}, {0x9A, 0xC8}, {0x87, 0xC9}};
    const unsigned char* s = (const unsigned char*)*p;
    int c = *s++, r = '?' - 0x20;
    if (c >= 0x20 && c < 0x7F) {
        r = c - 0x20;
    } else if (c == 0xC3 && *s) {
        int u = *s++;
        for (unsigned i = 0; i < sizeof(kAcento) / sizeof(kAcento[0]); i++)
            if (kAcento[i][0] == u) r = kAcento[i][1];
    } else if (c == 0xC2 && *s) {
        int u = *s++;
        r = u == 0xBA ? 0xCA : u == 0xAA ? 0xCB : '?' - 0x20;
    }
    *p = (const char*)s;
    return r;
}

// O caractere msx (PS2SDK) para o próximo caractere: os acentos na metade de cima dela.
static int letra_msx(const char** p) {
    static const unsigned char kMsx[][2] = {{0xA1, 0xA0}, {0xA0, 0x85}, {0xA2, 0x83}, {0xA3, 0xB1}, {0xA7, 0x87},
                                            {0xA9, 0x82}, {0xAA, 0x88}, {0xAD, 0xA1}, {0xB3, 0xA2}, {0xB4, 0x93},
                                            {0xB5, 0xB5}, {0xBA, 0xA3}, {0xBC, 0x81}, {0x87, 0x80}, {0x89, 0x90},
                                            {0x83, 0xB0}, {0x95, 0xB4}};
    const unsigned char* s = (const unsigned char*)*p;
    int c = *s++;
    if (c == 0xC3 && *s) {
        int u = *s++;
        c = '?';
        for (unsigned i = 0; i < sizeof(kMsx) / sizeof(kMsx[0]); i++)
            if (kMsx[i][0] == u) c = kMsx[i][1];
    }
    *p = (const char*)s;
    return c;
}

static int ponto_fonte(int cel, int x, int y) {
    int u = (cel & 15) * 8 + x, v = (cel >> 4) * 8 + y;
    return (tema->fonte[v][u >> 2] >> ((u & 3) * 4)) & 15;
}

static signed char tinta_esq[256], tinta_dir[256];
static int tinta_feita;

static void mede_tinta(void) {
    for (int c = 0; c < 256; c++) {
        int esq = 8, dir = -1;
        for (int x = 0; x < 8; x++)
            for (int y = 0; y < 8; y++)
                if (ponto_fonte(c, x, y)) esq = x < esq ? x : esq, dir = x > dir ? x : dir;
        tinta_esq[c] = (signed char)(dir < 0 ? 0 : esq), tinta_dir[c] = (signed char)dir;
    }
    tinta_feita = 1;
}

static int avanco(int cel) {
    if (cel == 0 || tinta_dir[cel] < 0) return 4;
    return tinta_dir[cel] - tinta_esq[cel] + 2;
}

static int largura(const char* s, int esc) {
    int n = 0;
    if (tema) {
        if (!tinta_feita) mede_tinta();
        while (*s) n += avanco(celula(&s)) * esc;
        return n ? n - esc : 0;
    }
    while (*s) letra_msx(&s), n++;
    return n ? n * 6 * esc - esc : 0;
}

// O tom de cada linha da letra: claro em cima, mais escuro embaixo (como o texto dos menus do jogo).
static uint32_t tom(uint32_t c, int linha) {
    int k = 256 - linha * 14;
    return (((c >> 16) & 255) * (uint32_t)k / 256) << 16 | (((c >> 8) & 255) * (uint32_t)k / 256) << 8 |
           ((c & 255) * (uint32_t)k / 256);
}

static void texto(int x, int y, const char* s, uint32_t c, int esc) {
    if (tema) {
        if (!tinta_feita) mede_tinta();
        while (*s) {
            int cel = celula(&s);
            if (cel && tinta_dir[cel] >= 0) {
                int e = tinta_esq[cel];
                for (int passo = 0; passo < 2; passo++)
                    for (int yy = 0; yy < 8; yy++)
                        for (int xx = e; xx <= tinta_dir[cel]; xx++)
                            if (ponto_fonte(cel, xx, yy)) {
                                if (passo == 0) fill(x + (xx - e + 1) * esc, y + (yy + 1) * esc, esc, esc, 0x080810);
                                else fill(x + (xx - e) * esc, y + yy * esc, esc, esc, tom(c, yy));
                            }
            }
            x += avanco(cel) * esc;
        }
        return;
    }
    while (*s) {
        const unsigned char* g = msx + letra_msx(&s) * 8;
        for (int r = 0; r < 8; r++)
            for (int k = 0; k < 6; k++)
                if (g[r] & (0x80 >> k)) fill(x + k * esc, y + r * esc, esc, esc, c);
        x += 6 * esc;
    }
}

static void texto_em(int x0, int w, int y, const char* s, uint32_t c) {
    texto(x0 + (w - largura(s, 1)) / 2, y, s, c, 1);
}

static void titulo(int y, const char* s, uint32_t c, int esc) {
    texto((W - largura(s, esc)) / 2, y, s, c, esc);
}

// ---- o fundo e as caixas: a pedra da tela título ----

static uint32_t fundo_cor[256], pedra_cor[2][256]; // a pedra escurecida (fundo) e clara (molduras; 1 = marcada)

void ta_tema(const TemaSotn* t) {
    tema = t;
    tinta_feita = 0;
    if (!t) return;
    for (int i = 0; i < 256; i++) {
        uint16_t c = t->fundo_pal[i];
        int r = (c & 31) << 3, g = (c >> 5 & 31) << 3, b = (c >> 10 & 31) << 3;
        fundo_cor[i] = (uint32_t)(r * 62 / 100 + 4) << 16 | (uint32_t)(g * 62 / 100 + 4) << 8 | (uint32_t)(b * 62 / 100 + 12);
        int rr = r * 5 / 4 + 12, gg = g * 5 / 4 + 12, bb = b * 5 / 4 + 20;
        pedra_cor[0][i] = (uint32_t)(rr > 255 ? 255 : rr) << 16 | (uint32_t)(gg > 255 ? 255 : gg) << 8 |
                          (uint32_t)(bb > 255 ? 255 : bb);
        rr = r * 3 / 2 + 30, gg = g * 4 / 3 + 20, bb = b;
        pedra_cor[1][i] = (uint32_t)(rr > 255 ? 255 : rr) << 16 | (uint32_t)(gg > 255 ? 255 : gg) << 8 |
                          (uint32_t)(bb > 255 ? 255 : bb);
    }
}

int ta_com_tema(void) { return tema != NULL; }

// A pedra (sem o rosto: um canto liso dela) num retângulo.
static void pedra_ret(int x, int y, int w, int h, int ouro) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < H; j++) {
        const uint8_t* s = tema->fundo[(j * 3) % 96 + 140];
        for (int i = x < 0 ? 0 : x; i < x + w && i < W; i++) px[j * W + i] = pedra_cor[ouro][s[(i * 3) % 80]];
    }
}

static void moldura_pedra(int x, int y, int w, int h, int b, int ouro) {
    pedra_ret(x, y, w, b, ouro), pedra_ret(x, y + h - b, w, b, ouro);
    pedra_ret(x, y + b, b, h - 2 * b, ouro), pedra_ret(x + w - b, y + b, b, h - 2 * b, ouro);
    contorno(x, y, w, h, 1, 0x08080C);
    contorno(x + b - 1, y + b - 1, w - 2 * b + 2, h - 2 * b + 2, 1, ouro ? 0xFFE8A0 : 0x202028);
}

// O azul-noite das janelas do jogo.
static void janela(int x, int y, int w, int h) {
    for (int j = 0; j < h; j++)
        fill(x, y + j, w, 1, (uint32_t)(8 + j * 4 / h) << 16 | (uint32_t)(10 + j * 6 / h) << 8 | (uint32_t)(52 - j * 24 / h));
}

static void caixa(int x, int y, int w, int h, int ouro) {
    if (!tema) {
        fill(x, y, w, h, 0x0A0C24);
        contorno(x, y, w, h, ouro ? 2 : 1, ouro ? OURO : BORDA);
        return;
    }
    janela(x, y, w, h);
    moldura_pedra(x - 2, y - 2, w + 4, h + 4, 4, ouro);
}

// Linha de opção: o cursor vermelho dos menus do jogo na marcada.
static void barra(int x, int y, int w, int h, int marcada) {
    if (marcada) {
        for (int j = 0; j < h; j++)
            fill(x, y + j, w, 1, (uint32_t)(200 - j * 110 / h) << 16 | (uint32_t)(20 - j * 12 / h) << 8 | (uint32_t)(40 - j * 24 / h));
        contorno(x, y, w, h, 1, 0xFFE8A0);
    } else {
        janela(x, y, w, h);
        contorno(x, y, w, h, 1, tema ? 0x505068 : BORDA);
    }
}

// A joia vermelha que gira ao lado da linha marcada (9 x 12).
static void joia(int x, int y, int frame) {
    float c = cosf((float)(frame % 64) * 6.2831853f / 64.0f);
    int meia = (int)(fabsf(c) * 4.5f + 0.5f);
    for (int j = 0; j < 12; j++) {
        int d = j < 6 ? j : 11 - j, larg = (d * meia + 2) / 5 * 2 + 1;
        fill(x + 4 - larg / 2, y + j, larg, 1, j < 3 ? 0xFF8080 : j < 7 ? 0xE02030 : 0x900818);
    }
}

// Dois losangos ao lado do título.
static void joias_do_titulo(int larg_titulo, int y) {
    int meia = larg_titulo / 2 + 10;
    joia(W / 2 - meia - 9, y, 0), joia(W / 2 + meia, y, 0);
}

static void fundo(int frame) {
    if (!tema) {
        for (int y = 0; y < H; y++) fill(0, y, W, 1, (uint32_t)(4 + y * 8 / H) << 16 | 6u << 8 | (uint32_t)(20 + y * 20 / H));
        contorno(10, 8, W - 20, H - 16, 2, OURO);
        return;
    }
    // a pedra corre devagar de um lado ao outro (64 pontos de folga), o rosto no meio
    int curso = TEMA_FUNDO_W - W, t = (frame / 4) % (2 * curso), d = t < curso ? t : 2 * curso - t;
    for (int y = 0; y < H; y++) {
        const uint8_t* s = tema->fundo[y] + d;
        uint32_t* p = px + y * W;
        for (int x = 0; x < W; x++) p[x] = fundo_cor[s[x]];
    }
    moldura_pedra(6, 4, W - 12, H - 8, 6, 0);
}

// Com a pedra atrás, uma faixa escura atrás do texto solto, para ler.
static void faixa(int y, int h) {
    if (tema) mistura(18, y, W - 36, h, 0x04040C, 200);
}

// O logo do jogo (256 x 62), com a transparência dele.
static void logo(int x, int y) {
    for (int j = 0; j < TEMA_LOGO_H; j++)
        for (int i = 0; i < TEMA_LOGO_W; i++) {
            uint32_t c = tema->logo[j][i];
            int a = (int)(c >> 24);
            if (a && (unsigned)(x + i) < W && (unsigned)(y + j) < H) {
                uint32_t* p = &px[(y + j) * W + x + i];
                uint32_t r = ((c >> 16 & 255) * (uint32_t)a + (*p >> 16 & 255) * (255u - (uint32_t)a)) / 255,
                         g = ((c >> 8 & 255) * (uint32_t)a + (*p >> 8 & 255) * (255u - (uint32_t)a)) / 255,
                         b = ((c & 255) * (uint32_t)a + (*p & 255) * (255u - (uint32_t)a)) / 255;
                *p = r << 16 | g << 8 | b;
            }
        }
}

// ---- desenhos pequenos ----

static void seta(int x, int cy, int dir, uint32_t c) {
    for (int i = 0; i < 4; i++) fill(dir < 0 ? x + i : x + 3 - i, cy - i, 1, 2 * i + 1, c);
}

static void seta_v(int cx, int y, int dir, uint32_t c) {
    for (int i = 0; i < 5; i++) fill(cx - i, dir < 0 ? y + i : y - i, 2 * i + 1, 1, c);
}

static void elipse(int cx, int cy, float rx, float ry, uint32_t c) {
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 720; i++) {
            float a = (float)i * 3.14159265f / 360.0f;
            fill(cx + (int)lroundf((rx - k) * cosf(a)), cy + (int)lroundf((ry - k) * sinf(a)), 1, 1, c);
        }
}

// TV pequena com o castelo na noite. larga: 16:9, com as faixas a mais marcadas.
static void tv(int x, int y, int larga) {
    int sw = larga ? 44 : 33, sh = 24, tw = sw + 6, th = sh + 6, sx = x + 3, sy = y + 3;
    fill(x, y, tw, th, 0x5A6070);
    fill(x + 1, y + 1, tw - 2, th - 2, 0x2B2F3A);
    for (int j = 0; j < sh; j++) fill(sx, sy + j, sw, 1, (uint32_t)(8 + j) << 16 | (uint32_t)(8 + j) << 8 | (uint32_t)(40 + j * 2));
    fill(sx + sw - 9, sy + 3, 4, 4, 0xF0E8C0); // a lua
    fill(sx + sw / 2 - 6, sy + 8, 12, sh - 8, 0x181020), fill(sx + sw / 2 - 2, sy + 3, 4, 6, 0x181020); // o castelo
    fill(sx, sy + sh - 3, sw, 3, 0x282030);
    if (larga) {
        int f = sw * 54 / 428 + 1;
        mistura(sx, sy, f, sh, OURO, 90), mistura(sx + sw - f, sy, f, sh, OURO, 90);
    }
    fill(x + tw / 2 - 5, y + th, 10, 2, 0x2B2F3A);
}

// ---- AJUSTES ----

enum { LX = 28, LW = W - 56, LINHA_Y = 44 + OY, LINHA_H = 14, LINHA_PASSO = 16, VALOR_X = 152 };

static const char* rotulo(int l) {
    switch (l) {
    case TA_VIDEO: return T("Vídeo", "Video");
    case TA_TELA: return T("Tela", "Screen");
    case TA_IDIOMA: return T("Idioma", "Language");
    default: return T("Trapaças", "Cheats");
    }
}

static const char* valor(const TaAjustes* a, int l) {
    static char s[24];
    switch (l) {
    case TA_VIDEO: return a->video ? "480p" : "240p";
    case TA_TELA: return a->tela ? "16:9" : "4:3";
    case TA_IDIOMA: return a->idioma ? "English" : "Português";
    default:
        if (!a->trapacas) return T("nenhuma", "none");
        snprintf(s, sizeof(s), a->trapacas == 1 ? T("1 ligada", "1 on") : T("%d ligadas", "%d on"), a->trapacas);
        return s;
    }
}

static void linha_ajuste(const TaAjustes* a, int l, int frame) {
    int y = LINHA_Y + l * LINHA_PASSO, marcada = a->linha == l, fim = LX + LW - 8;
    barra(LX, y, LW, LINHA_H, marcada);
    if (marcada) joia(LX + 3, y + 1, frame);
    texto(LX + 16, y + 3, rotulo(l), marcada ? BRANCO : PERGAMINHO, 1);
    texto_em(VALOR_X, fim - VALOR_X, y + 3, valor(a, l), marcada ? BRANCO : PERGAMINHO);
    uint32_t c = marcada ? OURO : 0x606080;
    int pulo = marcada && (frame / 15) % 2;
    seta(VALOR_X + 2 - pulo, y + LINHA_H / 2, -1, c);
    seta(fim - 6 + pulo, y + LINHA_H / 2, 1, c);
}

static void botao_jogar(const TaAjustes* a, int frame) {
    int w = 96, x = (W - w) / 2, y = LINHA_Y + TA_JOGAR * LINHA_PASSO + 2, marcado = a->linha == TA_JOGAR;
    barra(x, y, w, LINHA_H, marcado);
    texto_em(x, w, y + 3, T("JOGAR", "PLAY"), marcado ? BRANCO : PERGAMINHO);
    if (marcado) joia(x - 14, y + 1, frame), joia(x + w + 5, y + 1, frame + 32);
}

static void painel(const TaAjustes* a) {
    const int x = LX, y = 136 + OY, w = LW, h = 41, tx = x + 8, l1 = y + 6, l2 = y + 17, l3 = y + 28;
    caixa(x, y, w, h, 0);
    switch (a->linha) {
    case TA_VIDEO:
        texto(tx, l1, a->video ? T("480p: componente ou HDMI.", "480p: component or HDMI.")
                               : T("240p: cabo AV, qualquer TV.", "240p: AV cable, any TV."), BRANCO, 1);
        texto(tx, l2, a->video ? T("Sem imagem, volta sozinho.", "No picture: it comes back.")
                               : T("O mais parecido com o PS1.", "The closest to the PS1."), PERGAMINHO, 1);
        texto(tx, l3, T("Muda ao apertar X.", "Changes when you press X."), CINZA, 1);
        break;
    case TA_TELA: {
        tv(x + 6, y + 6, a->tela);
        const float ry = 13.0f, rx = a->tela ? ry * 0.75f : ry; // no 16:9 a TV estica 4/3
        int cx = x + 76, cy = y + h / 2;
        elipse(cx, cy, rx, ry, OURO);
        fill(cx - 1, cy - 1, 3, 3, OURO);
        texto(x + 98, l1, a->tela ? T("16:9: TV larga (480p).", "16:9: wide TV (480p).")
                                  : T("4:3: TV de tubo.", "4:3: tube TV."), BRANCO, 1);
        texto(x + 98, l2, T("Círculo redondo:", "Round circle:"), PERGAMINHO, 1);
        texto(x + 98, l3, T("TV no modo certo.", "TV in the right mode."), PERGAMINHO, 1);
        break;
    }
    case TA_IDIOMA:
        texto(tx, l1, T("O idioma destas telas.", "The language of these screens."), BRANCO, 1);
        texto(tx, l2, T("O jogo segue a tradução", "The game follows the"), PERGAMINHO, 1);
        texto(tx, l3, T("que veio no pacote.", "translation in the package."), CINZA, 1);
        break;
    case TA_TRAPACAS:
        texto(tx, l1, T("Vida, corações e mais.", "Health, hearts and more."), BRANCO, 1);
        texto(tx, l2, T("X: vê a lista.", "X: see the list."), PERGAMINHO, 1);
        texto(tx, l3, T("No jogo: L2+R2+SELECT.", "In game: L2+R2+SELECT."), CINZA, 1);
        break;
    default:
        texto(tx, l1, T("X ou START: começa.", "X or START: start."), BRANCO, 1);
        texto(tx, l2, T("L2+R2+X: troca a tela.", "L2+R2+X: swaps the screen."), PERGAMINHO, 1);
        texto(tx, l3, T("Tudo fica salvo.", "Everything is saved."), PERGAMINHO, 1);
        break;
    }
}

void ta_desenha(uint32_t* q, const unsigned char* letras, const TaAjustes* a, int frame) {
    char linha[64];
    px = q, msx = letras, idioma = a->idioma;
    fundo(frame);
    faixa(14 + OY, 24);
    faixa(183 + OY, 35);
    const char* tit = T("AJUSTES", "SETTINGS");
    titulo(17 + OY, tit, OURO, 2);
    joias_do_titulo(largura(tit, 2), 19 + OY);
    fill(W / 2 - 80, 36 + OY, 160, 1, 0xA08850);
    for (int l = 0; l < TA_JOGAR; l++) linha_ajuste(a, l, frame);
    botao_jogar(a, frame);
    painel(a);
    texto_em(0, W, 186 + OY, T("Setas: escolhe   X: joga", "Arrows: choose   X: play"), BRANCO);
    if (a->aviso) {
        texto_em(0, W, 197 + OY, a->aviso, LARANJA);
    } else if (a->segundos >= 0) {
        snprintf(linha, sizeof(linha), T("Começa em %d s.", "Starts in %d s."), a->segundos);
        texto_em(0, W, 197 + OY, linha, OURO);
    } else if (a->situacao) {
        texto_em(0, W, 197 + OY, a->situacao, CINZA);
    }
    texto_em(0, W, 208 + OY, T("Castlevania SOTN - Port para PS2", "Castlevania SOTN - PS2 port"), CINZA);
}

// ---- "a imagem apareceu?" ----

void ta_confirma(uint32_t* q, const unsigned char* letras, int video, int idi, int segundos, int frame) {
    char linha[64];
    px = q, msx = letras, idioma = idi;
    fundo(frame);
    faixa(40 + OY, 120);
    titulo(46 + OY, T("A IMAGEM APARECEU?", "CAN YOU SEE THIS?"), OURO, 2);
    fill(W / 2 - 80, 65 + OY, 160, 1, 0xA08850);
    snprintf(linha, sizeof(linha), T("X: fica com o %s.", "X: keep %s."), video ? "480p" : "240p");
    texto_em(0, W, 80 + OY, linha, BRANCO);
    texto_em(0, W, 92 + OY, T("Sem resposta, volta.", "No answer: it goes back."), PERGAMINHO);
    snprintf(linha, sizeof(linha), "%d", segundos < 0 ? 0 : segundos % 100);
    titulo(112 + OY, linha, OURO, 5);
}

// ---- a lista das trapaças ----

enum { TR_Y = 44 + OY, TR_H = 13, TR_VISIVEIS = 10 };

void ta_trapacas(uint32_t* q, const unsigned char* letras, const TaTrapaca* t, int n, int cursor, const char* lugar,
                 int no_jogo, int idi, int frame) {
    px = q, msx = letras, idioma = idi;
    fundo(frame);
    faixa(14 + OY, 24);
    const char* tit = T("TRAPAÇAS", "CHEATS");
    titulo(17 + OY, tit, OURO, 2);
    joias_do_titulo(largura(tit, 2), 19 + OY);
    fill(W / 2 - 80, 36 + OY, 160, 1, 0xA08850);
    caixa(LX, TR_Y - 3, LW, TR_VISIVEIS * TR_H + 6, 0);
    int topo = cursor - TR_VISIVEIS / 2;
    if (topo > n - TR_VISIVEIS) topo = n - TR_VISIVEIS;
    if (topo < 0) topo = 0;
    for (int i = 0; i < TR_VISIVEIS && topo + i < n; i++) {
        const TaTrapaca* tr = &t[topo + i];
        int y = TR_Y + i * TR_H, marcada = topo + i == cursor;
        if (marcada) {
            barra(LX + 2, y - 1, LW - 4, TR_H, 1);
        }
        contorno(LX + 7, y + 1, 9, 9, 1, tr->ligada ? OURO : 0x606080);
        if (tr->ligada) fill(LX + 9, y + 3, 5, 5, OURO);
        texto(LX + 22, y + 2, tr->nome, !tr->valida ? CINZA : marcada ? BRANCO : tr->ligada ? OURO : PERGAMINHO, 1);
    }
    uint32_t c = (frame / 15) % 2 ? OURO : 0x606080;
    if (topo > 0) seta_v(W / 2, TR_Y - 9, -1, c);
    if (topo + TR_VISIVEIS < n) seta_v(W / 2, TR_Y + TR_VISIVEIS * TR_H + 9, 1, c);
    faixa(183 + OY, 35);
    texto_em(0, W, 186 + OY,
             no_jogo ? T("X: liga   O: volta ao jogo", "X: toggle   O: back to game") : T("X: liga   O: volta", "X: toggle   O: back"),
             BRANCO);
    texto_em(0, W, 197 + OY, lugar, CINZA);
    texto_em(0, W, 208 + OY, T("O save muda se salvar.", "The save changes if you save."), CINZA);
}

// ---- a abertura: o título e o apoio ----

void ta_titulo(uint32_t* q, const unsigned char* letras, const char* versao, int frame) {
    px = q, msx = letras, idioma = 0;
    fundo(frame);
    faixa(44 + OY, 128);
    if (tema) logo((W - TEMA_LOGO_W) / 2, 50 + OY);
    else titulo(70 + OY, "CASTLEVANIA", OURO, 3);
    fill(W / 2 - 100, 118 + OY, 200, 1, 0xA08850);
    texto_em(0, W, 126 + OY, "Port para PlayStation 2", BRANCO);
    texto_em(0, W, 146 + OY, versao, CINZA);
    texto_em(0, W, 158 + OY, "Projeto de fã, grátis", CINZA);
}

void ta_apoio(uint32_t* q, const unsigned char* letras, int frame, int pode_seguir, const char* qr, int n) {
    static const struct {
        const char* t;
        uint32_t c;
    } linhas[] = {{"Este port é grátis", BRANCO}, {"e sempre vai ser.", BRANCO}, {"", 0},
                  {"Se ele te divertiu,", PERGAMINHO}, {"ajude a fazer os", PERGAMINHO},
                  {"próximos ports", PERGAMINHO}, {"para o PS2.", PERGAMINHO}, {"", 0},
                  {"Pix: aponte a câmera", OURO}, {"do celular para o QR.", OURO}};
    px = q, msx = letras, idioma = 0;
    fundo(frame);
    faixa(14 + OY, 24);
    titulo(17 + OY, "APOIE O PROJETO", OURO, 2);
    joias_do_titulo(largura("APOIE O PROJETO", 2), 19 + OY);
    fill(W / 2 - 90, 36 + OY, 180, 1, 0xA08850);
    caixa(LX - 6, 44 + OY, 160, 120, 0);
    for (int i = 0; i < (int)(sizeof(linhas) / sizeof(linhas[0])); i++)
        if (linhas[i].t[0]) texto(LX + 2, 51 + OY + i * 11, linhas[i].t, linhas[i].c, 1);
    // o QR: 2 pontos por módulo e 3 módulos de borda branca, numa moldura de pedra
    const int m = 2, b = 3, lado = (n + 2 * b) * m, qx = W - LX - lado, qy = 44 + OY + (120 - lado) / 2;
    if (tema) moldura_pedra(qx - 6, qy - 6, lado + 12, lado + 12, 4, 1);
    else fill(qx - 3, qy - 3, lado + 6, lado + 6, OURO);
    fill(qx, qy, lado, lado, 0xFFFFFF);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (qr[y * (n + 1) + x] == '1') fill(qx + (b + x) * m, qy + (b + y) * m, m, m, 0);
    faixa(172 + OY, 44);
    texto_em(0, W, 176 + OY, "ko-fi.com/guilhermesoti", PERGAMINHO);
    texto_em(0, W, 188 + OY, "github.com/portretrogames", PERGAMINHO);
    if (pode_seguir && (frame / 30) % 2 == 0) texto_em(0, W, 202 + OY, "X ou START: jogar", BRANCO);
    else if (!pode_seguir) texto_em(0, W, 202 + OY, "Retrogames Patos de Minas", CINZA);
}
