#!/usr/bin/env python3
# Imagens com texto em português (docs/TRADUCAO.md, "Imagens"). As imagens do
# jogo (F_*.BIN do disco) não mudam: no build, este script monta as partes da
# VRAM do PS1 que elas ocupam, refaz só o retângulo do texto (com letras tiradas
# das próprias imagens do jogo, rearranjadas) e grava imagens_pt.h: para cada
# retângulo, a soma (FNV-1a) do original e a RECEITA dos pontos novos. No PS2,
# depois de cada LoadImage, ps2/psyz_ps2/ps2_imagens_pt.c confere a soma,
# monta a imagem com o que o jogo leu do disco do jogador e troca.
#
# Nenhum ponto do disco pode ir para o .h (o ELF em português é público): cada
# ponto lido da VRAM é um Ponto, que lembra de onde veio, e sai na receita como
# "copie daqui"; só vai como número o que foi desenhado neste arquivo ou com
# fonte livre. Ao mexer: nunca passar um valor lido do disco para int/str.
#
#   python3 imagens.py gera <pasta>         # imagens_pt.h
#   python3 imagens.py mostra <pasta>       # PNGs antes/depois (para conferir)
import sys
from pathlib import Path

AQUI = Path(__file__).resolve().parents[2]  # Codigo/
DISCO = AQUI / "referencia/sotn-decomp/disks/us"

# posição de cada bloco de 8 KB (32x128 pontos de 16 bits) dos F_*.BIN na VRAM
# (src/dra/cd.c: D_800AC998, func_801080DC, CdCallback_0/StageChr)
COLUNAS = [0x200, 0x220, 0x200, 0x220, 0x240, 0x260, 0x240, 0x260, 0x280, 0x2A0,
           0x280, 0x2A0, 0x2C0, 0x2E0, 0x2C0, 0x2E0, 0x300, 0x320, 0x300, 0x320,
           0x340, 0x360, 0x340, 0x360, 0x380, 0x3A0, 0x380, 0x3A0, 0x3C0, 0x3E0,
           0x3C0, 0x3E0]


class Ponto(int):
    """Ponto de 4 bits lido do disco, com o lugar dele na VRAM (de = x, y)."""

    def __new__(cls, valor, x, y):
        p = super().__new__(cls, valor)
        p.de = (x, y)
        return p


class Vram:
    """VRAM do PS1 (1024x512 pontos de 16 bits) como lista de linhas."""

    def __init__(self):
        self.v = [[0] * 1024 for _ in range(512)]

    def carrega(self, *arquivos):
        dados = b"".join((DISCO / a).read_bytes() for a in arquivos)
        for i in range(len(dados) // 0x2000):
            x = COLUNAS[i & 31]
            y = ((i << 6) & 0x80) + (0x100 if i >= 32 else 0)
            b = dados[i * 0x2000:(i + 1) * 0x2000]
            for r in range(128):
                lin = self.v[y + r]
                for k in range(32):
                    lin[x + k] = b[r * 64 + 2 * k] | b[r * 64 + 2 * k + 1] << 8
        return self

    def carrega_jogo(self, arquivo):
        """F_GAME.BIN / F_GAME2.BIN (CdCallback_1 do cd.c): blocos em y 0x100
        ou 0x180; o 0x1A só tem 127 linhas (de 0x181); o 0x20 é 256x16 em
        0,0xF0 (paletas)."""
        dados = (DISCO / arquivo).read_bytes()
        for i in range(len(dados) // 0x2000):
            b = dados[i * 0x2000:(i + 1) * 0x2000]
            if i == 0x20:
                x, y, w, h = 0, 0xF0, 256, 16
            else:
                x, y, w, h = COLUNAS[i & 31], ((i << 6) & 0x80) + 0x100, 32, 128
                if i == 0x1A:
                    y, h = 0x181, 0x7F
            for r in range(h):
                lin = self.v[y + r]
                for k in range(w):
                    o = (r * w + k) * 2
                    lin[x + k] = b[o] | b[o + 1] << 8
        return self

    # 4 bits por ponto: x em pontos de 4 bits (= 4 * x da VRAM)
    def le4(self, x, y, w, h):
        return [[Ponto((self.v[y + j][(x + i) // 4] >> (4 * ((x + i) % 4))) & 15, x + i, y + j)
                 for i in range(w)] for j in range(h)]

    def grava4(self, x, y, img):
        for j, lin in enumerate(img):
            for i, c in enumerate(lin):
                hw = self.v[y + j][(x + i) // 4]
                s = 4 * ((x + i) % 4)
                self.v[y + j][(x + i) // 4] = (hw & ~(15 << s)) | (c << s)

    def bloco(self, x, y, w, h):  # pontos de 16 bits
        return [self.v[y + j][x + i] for j in range(h) for i in range(w)]


def fnv(pontos):
    h = 0x811C9DC5
    for p in pontos:
        for b in (p & 0xFF, p >> 8):
            h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def vazia(w, h):
    return [[0] * w for _ in range(h)]


def cola(dst, src, x, y):
    for j, lin in enumerate(src):
        for i, c in enumerate(lin):
            if 0 <= y + j < len(dst) and 0 <= x + i < len(dst[0]) and (
                    c or not dst[y + j][x + i]):  # o vazio do disco também: a
                dst[y + j][x + i] = c             # receita copia a letra inteira


def colunas_vazias(img):
    return [all(lin[i] == 0 for lin in img) for i in range(len(img[0]))]


def separa(img, sombra=None):
    """Letras de uma faixa de texto: [(x0, x1)] das colunas não vazias. Com
    sombra (índice da cor da sombra), separa pelas colunas sem cor de letra
    (a sombra de uma letra encosta na seguinte) e põe a coluna de sombra que
    sobra à direita de cada letra junto dela."""
    if sombra is not None:
        so = [[0 if c == sombra else c for c in lin] for lin in img]
        out = separa(so)
        larg = len(img[0])
        return [(a, min(b + 1, larg, out[k + 1][0] if k + 1 < len(out) else larg))
                for k, (a, b) in enumerate(out)]
    vaz, out, x0 = colunas_vazias(img), [], None
    for i, v in enumerate(vaz + [True]):
        if not v and x0 is None:
            x0 = i
        elif v and x0 is not None:
            out.append((x0, i))
            x0 = None
    return out


def recorta(img, x0, x1):
    return [lin[x0:x1] for lin in img]


# ---------------------------------------------------------------- SEL
# Títulos dos menus (128x32, tpage 0xC = x 0x300, clut 0x200; select.c
# g_MenuHeadGfxU/V) refeitos com as letras góticas 16x16 da própria tela
# (utils.c D_8018046C: 'a' em u 0x80 v 0xB0...). F_SEL.BIN vai para x 0x200 e a
# mesma imagem aparece em x 0x300 (tpage 0xC): os dois lugares são conferidos.
SEL_LETRAS = "abcdefghijklmnopqrstuvwxyz&!-.'?"
SEL_TITULOS = {  # (u, v): texto (uma ou duas linhas, separadas por |)
    (0x00, 0xC0): "seu nome",      # Name entry (jogo novo)
    (0x80, 0x90): "carregar",      # File select
    (0x00, 0xE0): "mudar|nome",    # Name change
    (0x00, 0x80): "copiar",        # File copy
    (0x00, 0xA0): "apagar",        # File delete
}
# 'ã' para "cartão" (DrawString16x16 "no card"): fica na célula do '?', que
# nenhum texto 16x16 usa; o utils.c (patch) troca o '?' da tabela pelo código.
SEL_TIL = ["...2442....2....",
           "..2..24442......"]


def sel_glifo(vr, base, ch):
    k = SEL_LETRAS.index(ch)
    u, v = 0x80 + (k % 8) * 16, 0xB0 + (k // 8) * 16
    return vr.le4(base * 4 + u, v, 16, 16)


def sel_a_til(vr, base):
    a = sel_glifo(vr, base, "a")
    linhas = [l for i, l in enumerate(a) if i not in (5, 9)]  # 16 -> 14 linhas
    g = vazia(16, 16)
    cola(g, [[".123456789ABCDEF".index(c) for c in l] for l in SEL_TIL], 0, 0)
    cola(g, linhas, 0, 2)
    return g


def sel_titulo(vr, base, texto):
    img = vazia(128, 32)
    linhas = texto.split("|")
    y = 8 if len(linhas) == 1 else 0
    for t in linhas:
        largura = sum(8 if c == " " else 16 for c in t)
        x = (len(img[0]) - largura) // 2
        for c in t:
            if c != " ":
                cola(img, sel_glifo(vr, base, c), x, y)
            x += 8 if c == " " else 16
        # 2ª linha em 17: em v 0xE0 a linha 16 do título é a 0xF0 (PRESERVA,
        # paleta); a última linha das letras góticas é vazia e pode sobrar
        y += 17
    return img


def trocas_sel():
    vr = Vram().carrega("ST/SEL/F_SEL.BIN")
    out = []
    for base in (0x200, 0x300):
        for (u, v), t in SEL_TITULOS.items():
            out.append(("sel: " + t.replace("|", " "), base * 4 + u, v,
                        sel_titulo(vr, base, t)))
        out.append(("sel: ã (no lugar do ?)", base * 4 + 0xF0, 0xE0, sel_a_til(vr, base)))
    return vr, out


# ---------------------------------------------------------------- título
# "PRESS START BUTTON" (title.c: 3 faixas 128x16 em tpage 0x18, u 0x80,
# v 0xB0/0xC0/0xD0, a última com 32 de largura, desenhadas lado a lado).
# Refeito como "APERTE START" com as letras dele mesmo.
TIT_X, TIT_Y = 0x220 * 4, 0x1B0


def trocas_titulo():
    vr = Vram().carrega("BIN/F_TITLE0.BIN", "BIN/F_TITLE1.BIN")
    faixas = [vr.le4(TIT_X, TIT_Y + 16 * k, 128, 16) for k in range(3)]
    tira = [faixas[0][j] + faixas[1][j] + faixas[2][j][:32] for j in range(16)]
    letras = separa(tira, sombra=1)
    while len(letras) < 16:  # letras que se tocam (o "RT" de START): corta a
        k = max(range(len(letras)), key=lambda i: letras[i][1] - letras[i][0])
        a, b = letras[k]     # mais larga na coluna com menos cor de letra
        meio = range(a + (b - a) // 4, b - (b - a) // 4)
        c = min(meio, key=lambda x: sum(1 for lin in tira if lin[x] > 1))
        letras[k:k + 1] = [(a, c), (c, b)]
    if len(letras) != 16:
        raise SystemExit(f"imagens: PRESS START BUTTON com {len(letras)} letras (esperava 16)")
    glifo = {}
    for c, (x0, x1) in zip("PRESSSTARTBUTTON", letras):
        glifo.setdefault(c, recorta(tira, x0, x1))
    gap = letras[1][0] - letras[0][1]                       # entre letras
    espaco = letras[5][0] - letras[4][1]                    # entre palavras
    texto = "APERTE START"
    larg = sum(espaco if c == " " else len(glifo[c][0]) + gap for c in texto) - gap
    nova = vazia(288, 16)
    x = (288 - larg) // 2
    for c in texto:
        if c == " ":
            x += espaco
            continue
        cola(nova, glifo[c], x, 0)
        x += len(glifo[c][0]) + gap
    out = []
    for k, (a, b) in enumerate(((0, 128), (128, 256), (256, 288))):
        f = [lin[a:b] + faixas[k][j][b - a:] for j, lin in enumerate(nova)]
        out.append((f"título: APERTE START ({k + 1}/3)", TIT_X, TIT_Y + 16 * k, f))
    return vr, out


# ---------------------------------------------------------------- prólogo
# Legenda do começo do prólogo (DRA game_handlers.c: GT4 232x32 em tpage 0x1C,
# u 0 v 0, do F_TITLE): "JOURNEY BACK TO 1792 / and the Transylvanian
# countryside of Romania." O itálico da legenda tem letras que se encostam (não
# dá para recortar e rearranjar); o português é escrito com uma fonte livre do
# sistema parecida, em tons de cinza como os do original (índices 1..15).
PRO_X, PRO_Y, PRO_W, PRO_H = 0x300 * 4, 0x100, 232, 32
PRO_LINHAS = [("RETORNO A 1792", 12, 11), ("e ao interior da Transilvânia, na Romênia.", 13, 27)]
PRO_FONTES = ["/usr/share/fonts/truetype/lato/Lato-Italic.ttf",
              "/usr/share/fonts/truetype/dejavu/DejaVuSans-Oblique.ttf"]


def trocas_prologo():
    vr = Vram().carrega("BIN/F_TITLE0.BIN", "BIN/F_TITLE1.BIN")
    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        print("imagens: aviso: sem o Pillow (python3-pil), a legenda do prólogo fica em inglês")
        return vr, []
    fonte = next((f for f in PRO_FONTES if Path(f).exists()), None)
    if not fonte:
        print("imagens: aviso: sem fonte itálica (Lato/DejaVu), a legenda do prólogo fica em inglês")
        return vr, []
    im = Image.new("L", (PRO_W, PRO_H), 0)
    d = ImageDraw.Draw(im)
    for texto, tam, base in PRO_LINHAS:
        while True:
            f = ImageFont.truetype(fonte, tam)
            x0, _, x1, _ = d.textbbox((0, 0), texto, font=f, anchor="ls")
            if x1 - x0 <= PRO_W - 4 or tam <= 9:
                break
            tam -= 1
        d.text(((PRO_W - (x1 - x0)) // 2 - x0, base), texto, font=f, fill=255, anchor="ls")
    img = [[min(15, (im.getpixel((i, j)) * 15 + 127) // 255) for i in range(PRO_W)]
           for j in range(PRO_H)]
    # (a paleta é a de índice 0 do jogo, g_ClutIds[0] = 0x200,0xF0: a mesma
    # do inglês; por isso a linha 0xF0 fica de fora das trocas, PRESERVA)
    return vr, [("prólogo: legenda", PRO_X, PRO_Y, img)]


# ---------------------------------------------------------------- luta
# Palavras que aparecem na luta (DRA 7879C.c EntityGuardText, tabela
# D_800ACFEC: retângulos em tpage 0x1A = x 0x280, y 0x100, linhas de 8 pontos
# em v 0x4A, 0x53, 0x5C, 0x65, 0x6E, 0x77). Letras de 3x5 com contorno (índice
# 2), as duas linhas de cima no tom 4 e as três de baixo no 5. As palavras em
# português são maiores: a faixa inteira é refeita e os retângulos novos vão
# para guarda_pt.h, que o 7879C.c (patch) usa no lugar da tabela.
LUTA_X, LUTA_Y = 0x280 * 4, 0x100
LUTA_LINHAS = [0x4A, 0x53, 0x5C, 0x65, 0x6E, 0x77]
# o que fica onde está (pode ser usado fora da tabela): (v, u0, u1) livres
LUTA_LIVRE = {0x4A: (0x5A, 0x74), 0x53: (0x20, 0x80), 0x5C: (0x20, 0x80),
              0x65: (0x20, 0x80), 0x6E: (0x20, 0x80), 0x77: (0x20, 0x5F)}
# trocadas no mesmo lugar, porque há quem use as coordenadas fixas (st/
# entity_damage_display.h: GUARD em 0x43..0x59 e CRITICAL!! em 0x20..0x42, v
# 0x4A): (v, u inicial, largura, texto). DEFESA com E e F de 2 pontos para
# caber no lugar do GUARD; as entradas da tabela com o mesmo texto usam este.
LUTA_FIXAS = [(0x4A, 0x21, 33, "CRÍTICO!!"), (0x4A, 0x43, 22, "DEFESA"),
              (0x77, 0x60, 31, "FÍSICO")]
LUTA_ESTREITAS = {"E": ["##", "#.", "##", "#.", "##"], "F": ["##", "#.", "##", "#.", "#."]}
# a tabela, na ordem do D_800ACFEC (clut, modo do original)
LUTA_TABELA = [
    ("DEFESA", 0x185, 1), ("VENENO", 0x1B1, 1), ("MALDIÇÃO", 0x1B1, 1),
    ("PEDRA", 0x1B1, 1), ("ERROU!", 0x182, 1), ("+SOBE", 0x182, 1),
    ("PROTEÇÃO CONTRA", 0x182, 1), ("-CAI", 0x182, 1), ("DEFESA", 0x1B4, 2),
    ("ATAQUE", 0x1B4, 2), ("SORTE", 0x1B4, 2), ("INTELIGÊNCIA", 0x1B4, 2),
    ("FORÇA", 0x1B4, 2), ("FOGO", 0x1B8, 3), ("GELO", 0x1B8, 3),
    ("RAIO", 0x1B8, 3), ("MALDIÇÃO", 0x1B8, 3), ("SAGRADO", 0x1B8, 3),
    ("PEDRA", 0x1B8, 3), ("TREVAS", 0x1B8, 3), ("SAGRADO", 0x1B8, 3)]
# letras desenhadas (as que o original não tem) e acentos: um ponto na linha
# do contorno, em cima (agudo, circunflexo, til) ou embaixo (cedilha)
LUTA_NOVAS = {"B": ["##.", "#.#", "##.", "#.#", "##."],
              "Q": ["###", "#.#", "#.#", "###", "..#"],
              "V": ["#.#", "#.#", "#.#", "#.#", ".#."],
              # o "+" e o "-" do original sobem para o contorno: desenhados aqui
              "+": ["...", ".#.", "###", ".#.", "..."],
              "-": ["...", "...", "###", "...", "..."]}
LUTA_ACENTO = {"Í": ("I", -1), "É": ("E", -1), "Ê": ("E", -1), "Ã": ("A", -1),
               "Õ": ("O", -1), "Ó": ("O", -1), "Á": ("A", -1), "Ç": ("C", 1)}
LUTA_ORIG = [(0x4A, "CRITICAL!! GUARD MISS!!"), (0x53, "CURSE STONE POISON -DOWN"),
             (0x5C, "+UP STRENGTH INTELLIGENCE"), (0x65, "LUCKY DEFENCE OFFENCE"),
             (0x6E, "PROTECTION FROM FIRE DARK"), (0x77, "HOLY ICE THUNDER PHYSICAL")]


def luta_letras(vr):
    """Desenho 3x5 (ou 1x5) de cada letra das palavras do original: em cada
    casa, o Ponto do disco (letra: o tom da linha, 4 em cima e 5 embaixo;
    fora dela: contorno, 2)."""
    letras = {}
    for v, texto in LUTA_ORIG:
        img = vr.le4(LUTA_X, LUTA_Y + v, 128, 8)
        palavras = [p for p in separa(img) if p[0] >= 0x20]
        for (a, b), pal in zip(palavras, texto.split()):
            # separador: coluna sem tom de letra nas linhas 2..6
            cols = [i for i in range(a + 1, b - 1)
                    if any(img[r][i] >= 4 for r in range(2, 7))]
            grupos, g = [], [cols[0]]
            for c in cols[1:]:
                if c == g[-1] + 1:
                    g.append(c)
                else:
                    grupos.append(g)
                    g = [c]
            grupos.append(g)
            if len(grupos) != len(pal):
                raise SystemExit(f"imagens: luta: {pal} com {len(grupos)} letras")
            for ch, g in zip(pal, grupos):
                novo = [[img[r][c] for c in g] for r in range(2, 7)]
                velho = letras.setdefault(ch, novo)
                # algum ponto fora do tom da linha: pega o de outra letra igual
                if len(velho[0]) == len(novo[0]):
                    for r in range(5):
                        for c, (p, q) in enumerate(zip(velho[r], novo[r])):
                            if p >= 4 and p != luta_tom(r) and q == luta_tom(r):
                                velho[r][c] = q
    letras.update({c: luta_desenho(d) for c, d in LUTA_NOVAS.items()})
    return letras


def luta_tom(r):
    return 4 if r < 2 else 5


def luta_desenho(linhas):
    return [[luta_tom(r) if c == "#" else 2 for c in lin] for r, lin in enumerate(linhas)]


def luta_palavra(letras, texto, estreita=False):
    """Imagem de 8 linhas: palavras com contorno; espaço = 2 colunas vazias."""
    if estreita:
        letras = dict(letras, **{c: luta_desenho(d) for c, d in LUTA_ESTREITAS.items()})
    partes = []
    for pal in texto.split(" "):
        gl = []
        for ch in pal:
            base, ac = LUTA_ACENTO.get(ch, (ch, 0))
            if base not in letras:
                raise SystemExit(f"imagens: luta: sem a letra {base!r} ({texto})")
            gl.append((letras[base], ac))
        w = sum(len(g[0]) for g, _ in gl) + len(gl) + 1
        img = [[0] * w] + [[2] * w for _ in range(7)]
        x = 1
        for g, ac in gl:
            lg = len(g[0])
            for r, lin in enumerate(g):
                for i, c in enumerate(lin):
                    if c >= 2:
                        img[2 + r][x + i] = c
            if ac:
                img[1 if ac < 0 else 7][x + lg // 2] = 4 if ac < 0 else 5
            x += lg + 1
        partes.append(img)
    out = partes[0]
    for p in partes[1:]:
        out = [a + [0, 0] + b for a, b in zip(out, p)]
    return out


def trocas_luta():
    vr = Vram().carrega_jogo("BIN/F_GAME.BIN")
    letras = luta_letras(vr)
    faixa = vr.le4(LUTA_X + 0x20, LUTA_Y + 0x4A, 96, 0x80 - 0x4A)

    def poe(img, u, v):
        for j, lin in enumerate(img):
            for i, c in enumerate(lin):
                faixa[v - 0x4A + j][u - 0x20 + i] = c

    for v, (u0, u1) in LUTA_LIVRE.items():  # limpa o que vai ser refeito
        for j in range(9):
            if v - 0x4A + j < len(faixa):
                for u in range(u0, u1):
                    faixa[v - 0x4A + j][u - 0x20] = 0
    fixas = {}
    for v, u, w, t in LUTA_FIXAS:
        img = luta_palavra(letras, t)
        if len(img[0]) > w:
            img = luta_palavra(letras, t, estreita=True)
        fixas[t] = (u, v, u + w, v + 8)
        if len(img[0]) > w:
            raise SystemExit(f"imagens: luta: {t} não cabe ({len(img[0])} > {w})")
        for j in range(8):
            for i in range(w):
                faixa[v - 0x4A + j][u - 0x20 + i] = 0
        poe(img, u + (w - len(img[0])) // 2, v)
    # arruma as palavras da tabela nas faixas livres (maiores primeiro)
    livre = {v: [u0, u1] for v, (u0, u1) in LUTA_LIVRE.items()}
    lugar, feitas = {}, dict(fixas)
    for k in sorted(range(len(LUTA_TABELA)), key=lambda k: -len(luta_palavra(letras, LUTA_TABELA[k][0])[0])):
        t = LUTA_TABELA[k][0]
        if t in feitas:  # a mesma palavra em duas entradas: o mesmo desenho
            lugar[k] = feitas[t]
            continue
        img = luta_palavra(letras, t)
        w = len(img[0])
        cabe = [v for v in LUTA_LINHAS if livre[v][1] - livre[v][0] >= w]
        v = min(cabe, key=lambda v: livre[v][1] - livre[v][0]) if cabe else None  # a mais justa
        if v is None:
            raise SystemExit(f"imagens: luta: sem lugar para {t} ({w} pontos)")
        u = livre[v][0]
        livre[v][0] += w + 1
        poe(img, u, v)
        lugar[k] = feitas[t] = (u, v, u + w, v + 8)
    tab = [f"    0x{l:02X}, 0x{t:02X}, 0x{r:02X}, 0x{b:02X}, 0x{c:04X}, 0x{m:04X}, // {txt}"
           for (txt, c, m), (l, t, r, b) in zip(LUTA_TABELA, (lugar[k] for k in range(len(LUTA_TABELA))))]
    return vr, [("luta: palavras", LUTA_X + 0x20, LUTA_Y + 0x4A, faixa)], tab


# ---------------------------------------------------------------- carregando
# "Now Loading" (game_handlers.c AnimateNowLoading: u 0x80..0xFF, v 0xE8..0xFF
# em tpage 0x1A): itálico branco com contorno escuro (índice 1). "Carregando"
# com uma serifada itálica livre do sistema: cobertura -> 2..15, contorno 1 em volta.
CAR_X, CAR_Y, CAR_W, CAR_H = 0x2A0 * 4, 0x1E8, 128, 24
CAR_FONTES = ["/usr/share/fonts/truetype/liberation/LiberationSerif-Italic.ttf",
              "/usr/share/fonts/truetype/lato/Lato-BoldItalic.ttf",
              "/usr/share/fonts/truetype/lato/Lato-Italic.ttf",
              "/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf"]


def trocas_carregando():
    vr = Vram().carrega_jogo("BIN/F_GAME.BIN")
    try:
        from PIL import Image, ImageDraw, ImageFilter, ImageFont
    except ImportError:
        print("imagens: aviso: sem o Pillow, o Now Loading fica em inglês")
        return vr, []
    fonte = next((f for f in CAR_FONTES if Path(f).exists()), None)
    if not fonte:
        print("imagens: aviso: sem fonte itálica, o Now Loading fica em inglês")
        return vr, []
    texto, tam = "Carregando", 21
    im = Image.new("L", (CAR_W, CAR_H), 0)
    d = ImageDraw.Draw(im)
    while True:
        f = ImageFont.truetype(fonte, tam)
        x0, _, x1, _ = d.textbbox((0, 0), texto, font=f, anchor="ls")
        if x1 - x0 <= CAR_W - 10 or tam <= 10:
            break
        tam -= 1
    d.text(((CAR_W - (x1 - x0)) // 2 - x0, 17), texto, font=f, fill=255, anchor="ls")
    borda = im.point(lambda p: 255 if p > 40 else 0).filter(ImageFilter.MaxFilter(3))
    img = []
    for j in range(CAR_H):
        lin = []
        for i in range(CAR_W):
            a = im.getpixel((i, j))
            if a > 40:
                lin.append(min(15, 2 + (a * 13 + 127) // 255))
            elif borda.getpixel((i, j)):
                lin.append(1)
            else:
                lin.append(0)
        img.append(lin)
    return vr, [("Carregando", CAR_X, CAR_Y, img)]


# ---------------------------------------------------------------- ON/OFF
# Chave das relíquias (menu.c: MenuDrawSprite u 0 = ligada, u 0x30 =
# desligada, v 0x70, 47x15, tpage 0x1F = x 0x3C0, y 0x100). Cada imagem tem as
# duas caixas, a acesa (fundo 3, letra 1, contorno 5 em cima/esquerda e 6
# embaixo/direita) e a apagada (fundo 5, letra 4, contorno 6). Letras de 4
# linhas. ON/OFF -> SIM/NÃO.
CH_X, CH_Y = 0x3C0 * 4, 0x170
CH_LETRAS = {"S": ["111", "1..", "..1", "111"],
             "I": ["111", ".1.", ".1.", "111"],
             "M": ["1...1", "11.11", "1.1.1", "1...1"],
             "N": ["1..1", "11.1", "1.11", "1..1"],
             "A": [".11.", "1..1", "1111", "1..1"],
             "O": ["1111", "1..1", "1..1", "1111"]}
# (coluna inicial e final do fundo da caixa, acesa?, texto)
CH_CAIXAS = [(6, 23, True, "SIM"), (24, 43, False, "NÃO"),
             (55, 70, False, "SIM"), (72, 93, True, "NÃO")]


def trocas_chave():
    vr = Vram().carrega_jogo("BIN/F_GAME.BIN")
    img = vr.le4(CH_X, CH_Y, 96, 16)
    for c0, c1, acesa, texto in CH_CAIXAS:
        fundo, letra = (3, 1) if acesa else (5, 4)
        for r in range(5, 11):
            for c in range(c0, c1):
                img[r][c] = fundo
        tra = []
        for ch in texto:
            base, til = ("A", True) if ch == "Ã" else (ch, False)
            tra.append((CH_LETRAS[base], til))
        larg = sum(len(g[0]) for g, _ in tra) + len(tra) - 1
        x = c0 + (c1 - c0 - larg) // 2
        tinta = set()
        for g, til in tra:
            for r, lin in enumerate(g):
                for i, ch in enumerate(lin):
                    if ch == "1":
                        tinta.add((6 + r, x + i))
            if til:  # o til na linha de cima da caixa (a 5 é a do contorno)
                tinta.update({(5, x + 1), (5, x + 2)})
            x += len(g[0]) + 1
        for r, c in tinta:
            img[r][c] = letra
        for r in range(5, 11):
            for c in range(c0, c1):
                if (r, c) in tinta:
                    continue
                cima_esq = (r + 1, c) in tinta or (r, c + 1) in tinta
                baixo_dir = (r - 1, c) in tinta or (r, c - 1) in tinta
                if baixo_dir:
                    img[r][c] = 6
                elif cima_esq:
                    img[r][c] = 5 if acesa else 6
    return vr, [("chave SIM/NÃO", CH_X, CH_Y, img)]


def todas():
    for f in (trocas_sel, trocas_titulo, trocas_prologo, lambda: trocas_luta()[:2],
              trocas_carregando, trocas_chave):
        vr, lst = f()
        for nome, x, y, img in lst:
            yield vr, nome, x, y, img


# Linhas da VRAM que o jogo recarrega por cima (paletas): ficam como no disco
# mesmo dentro de um retângulo trocado (em x 0x200..0x2FF, a linha 0xF0 é
# recarregada sozinha depois do F_SEL: 512,240 256x1).
PRESERVA = [(0x200, 0xF0, 0x100, 1)]


def preservado(x, y):
    return any(px <= x < px + pw and py <= y < py + ph for px, py, pw, ph in PRESERVA)


# Receita de uma imagem: palavras de 16 bits, na ordem dos pontos (4 bits, linha
# a linha). Os 2 bits de cima são a ordem e os outros 14, quantos pontos:
OP_ZERO, OP_COR, OP_COPIA, OP_PONTOS = 0x0000, 0x4000, 0x8000, 0xC000
# ZERO: transparentes; COR: + a cor; COPIA: + a fonte + a posição nela (y *
# largura + x); PONTOS: + os pontos, 4 por palavra.
# Fontes: retângulos (x, y, w, h em pontos de 4 bits) de onde a receita copia. A
# própria imagem original também serve de fonte (o que não muda nela).
FONTES = [(b * 4 + 0x80, 0xB0, 128, 64) for b in (0x200, 0x300)]  # letras góticas


def fonte_de(p, fontes):
    x, y = p.de
    for k, (fx, fy, fw, fh) in enumerate(fontes):
        if fx <= x < fx + fw and fy <= y < fy + fh:
            return k, (y - fy) * fw + x - fx
    raise SystemExit(f"imagens: ponto {x},{y} fora das fontes")


def receita(img, fontes):
    """(palavras, máscara das fontes que usa)"""
    pts = [p for lin in img for p in lin]
    out, usa, i, n = [], 0, 0, len(pts)
    solto = []

    def despeja():
        if solto:
            out.append(OP_PONTOS | len(solto))
            for k in range(0, len(solto), 4):
                out.append(sum(int(c) << (4 * m) for m, c in enumerate(solto[k:k + 4])))
            solto.clear()

    while i < n:
        p = pts[i]
        fim = i + 1
        if isinstance(p, Ponto):
            k, pos = fonte_de(p, fontes)
            while fim < n and isinstance(pts[fim], Ponto) and \
                    fonte_de(pts[fim], fontes) == (k, pos + fim - i):
                fim += 1
            despeja()
            out += [OP_COPIA | (fim - i), k, pos]
            usa |= 1 << k
        else:
            while fim < n and not isinstance(pts[fim], Ponto) and pts[fim] == p:
                fim += 1
            if fim - i >= 8 or (p == 0 and fim - i >= 4):
                despeja()
                out += [OP_ZERO | (fim - i)] if p == 0 else [OP_COR | (fim - i), int(p)]
            else:
                solto.extend(pts[i:fim])
        i = fim
    despeja()
    if n >= 0x4000:
        raise SystemExit("imagens: imagem grande demais")
    return out, usa


def desfaz(rec, fontes, vr):
    """Os pontos da receita, como o PS2 monta (conferência)."""
    out, i = [], 0
    while i < len(rec):
        op, n = rec[i] & 0xC000, rec[i] & 0x3FFF
        i += 1
        if op == OP_ZERO:
            out += [0] * n
        elif op == OP_COR:
            out += [rec[i]] * n
            i += 1
        elif op == OP_COPIA:
            fx, fy, fw, _ = fontes[rec[i]]
            for p in range(rec[i + 1], rec[i + 1] + n):
                x, y = fx + p % fw, fy + p // fw
                out.append(vr.v[y][x // 4] >> (4 * (x % 4)) & 15)
            i += 2
        else:
            out += [rec[i + k // 4] >> (4 * (k % 4)) & 15 for k in range(n)]
            i += (n + 3) // 4
    return out


def gera(saida):
    saida = Path(saida)
    saida.mkdir(parents=True, exist_ok=True)
    todos = list(todas())
    fontes = FONTES + [(x, y, len(img[0]), len(img)) for _, _, x, y, img in todos]
    imgs, usadas = [], 0
    for vr, nome, x, y, img in todos:
        w4 = len(img[0])
        if x % 4 or w4 % 4:
            raise SystemExit(f"imagens: {nome}: fora do alinhamento de 4 pontos")
        hx, hw, h = x // 4, w4 // 4, len(img)
        orig = vr.bloco(hx, y, hw, h)
        if not any(orig):  # soma de zeros casaria com qualquer área limpa
            raise SystemExit(f"imagens: {nome}: o original está vazio no disco")
        eu = vr.le4(x, y, w4, h)
        img = [[eu[j][i] if preservado((x + i) // 4, y + j) else p
                for i, p in enumerate(lin)] for j, lin in enumerate(img)]
        novo = [sum(int(lin[4 * i + k]) << (4 * k) for k in range(4))
                for lin in img for i in range(hw)]
        if novo == orig:
            continue
        imgs.append((nome, (hx, y, hw, h), fnv(orig), fnv(novo), img, vr))
        for lin in img:
            for p in lin:
                if isinstance(p, Ponto):
                    usadas |= 1 << fonte_de(p, fontes)[0]
    vivas = [f for k, f in enumerate(fontes) if usadas >> k & 1]
    if len(vivas) > 32:
        raise SystemExit("imagens: mais de 32 fontes")
    # a soma de cada fonte sai da VRAM da imagem que a usa
    somas = {}
    corpo, itens, pos = [], [], 0
    for n, (nome, (hx, y, hw, h), so, sn, img, vr) in enumerate(imgs):
        rec, usa = receita(img, vivas)
        if desfaz(rec, vivas, vr) != [int(p) for lin in img for p in lin]:
            raise SystemExit(f"imagens: {nome}: a receita não refaz a imagem")
        for k, (fx, fy, fw, fh) in enumerate(vivas):
            if usa >> k & 1:
                s = fnv(vr.bloco(fx // 4, fy, fw // 4, fh))
                if somas.setdefault(k, s) != s:
                    raise SystemExit(f"imagens: {nome}: fonte {k} com dois conteúdos")
        corpo.append(f"static const uint16_t img_pt_{n}[] = {{ // {nome}")
        for k in range(0, len(rec), 16):
            corpo.append(",".join(f"0x{p:04x}" for p in rec[k:k + 16]) + ",")
        corpo.append("};")
        itens.append(f"    {{{hx}, {y}, {hw}, {h}, 0x{so:08x}u, 0x{sn:08x}u, "
                     f"img_pt_{n}, {len(rec)}, {pos}, 0x{usa:x}u}}, // {nome}")
        pos += hw * h
    txt = ["// Gerado por ferramentas/traducao/imagens.py (receitas: sem pontos do disco).",
           *corpo,
           "static const Ps2ImagemPt g_imagensPt[] = {", *itens, "};",
           f"#define IMAGENS_PT_N {len(itens)}",
           "static const Ps2FonteImg g_fontesPt[] = {",
           *(f"    {{{x // 4}, {y}, {w // 4}, {h}, 0x{somas[k]:08x}u}},"
             for k, (x, y, w, h) in enumerate(vivas)), "};",
           f"#define FONTES_PT_N {len(vivas)}",
           f"#define IMAGENS_PT_PONTOS {pos} // de 16 bits"]
    (saida / "imagens_pt.h").write_text("\n".join(txt) + "\n", encoding="utf-8")
    # retângulos novos das palavras da luta (7879C.c, patch: D_800ACFEC)
    (saida / "guarda_pt.h").write_text(
        "// Gerado por ferramentas/traducao/imagens.py: D_800ACFEC com as palavras em\n"
        "// português (left, top, right, bottom, clut, mode).\n"
        + "\n".join(trocas_luta()[2]) + "\n", encoding="utf-8")
    print(f"imagens: {len(itens)} receita(s), {len(vivas)} fonte(s)")


def mostra(saida):
    from PIL import Image
    saida = Path(saida)
    saida.mkdir(parents=True, exist_ok=True)
    for n, (vr, nome, x, y, img) in enumerate(todas()):
        antes = vr.le4(x, y, len(img[0]), len(img))
        w, h = len(img[0]), len(img)
        im = Image.new("L", (w, 2 * h + 2), 40)
        for j in range(h):
            for i in range(w):
                im.putpixel((i, j), antes[j][i] * 17)
                im.putpixel((i, h + 2 + j), img[j][i] * 17)
        im.resize((w * 4, (2 * h + 2) * 4), Image.NEAREST).save(saida / f"img_{n:02d}.png")
        print(f"{n:02d} {nome}")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] in ("gera", "mostra"):
        {"gera": gera, "mostra": mostra}[sys.argv[1]](sys.argv[2])
    else:
        print("uso: imagens.py gera|mostra <pasta>")
        sys.exit(2)
