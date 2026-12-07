#!/usr/bin/env python3
# Imagens com texto em português (docs/TRADUCAO.md, "Imagens"). As imagens do
# jogo (F_*.BIN do disco) não mudam: no build, este script monta as partes da
# VRAM do PS1 que elas ocupam, refaz só o retângulo do texto (com letras tiradas
# das próprias imagens do jogo, rearranjadas) e grava imagens_pt.h: para cada
# retângulo, a soma (FNV-1a) do original e os pontos novos. No PS2, depois de
# cada LoadImage, ps2/psyz_ps2/ps2_imagens_pt.c confere a soma e troca.
# O .h sai do disco do usuário: fica no build, fora do git.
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

    # 4 bits por ponto: x em pontos de 4 bits (= 4 * x da VRAM)
    def le4(self, x, y, w, h):
        return [[(self.v[y + j][(x + i) // 4] >> (4 * ((x + i) % 4))) & 15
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
            if c and 0 <= y + j < len(dst) and 0 <= x + i < len(dst[0]):
                dst[y + j][x + i] = c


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
                        sel_titulo(vr, 0x200, t)))
        out.append(("sel: ã (no lugar do ?)", base * 4 + 0xF0, 0xE0, sel_a_til(vr, 0x200)))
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


def todas():
    for f in (trocas_sel, trocas_titulo, trocas_prologo):
        vr, lst = f()
        for nome, x, y, img in lst:
            yield vr, nome, x, y, img


# Linhas da VRAM que o jogo recarrega por cima (paletas): ficam como no disco
# mesmo dentro de um retângulo trocado (em x 0x200..0x2FF, a linha 0xF0 é
# recarregada sozinha depois do F_SEL: 512,240 256x1).
PRESERVA = [(0x200, 0xF0, 0x100, 1)]


def preservado(x, y):
    return any(px <= x < px + pw and py <= y < py + ph for px, py, pw, ph in PRESERVA)


def gera(saida):
    saida = Path(saida)
    saida.mkdir(parents=True, exist_ok=True)
    corpo, itens = [], []
    for n, (vr, nome, x, y, img) in enumerate(todas()):
        w4 = len(img[0])
        if x % 4 or w4 % 4:
            raise SystemExit(f"imagens: {nome}: fora do alinhamento de 4 pontos")
        hx, hw, h = x // 4, w4 // 4, len(img)
        orig = vr.bloco(hx, y, hw, h)
        if not any(orig):  # soma de zeros casaria com qualquer área limpa
            raise SystemExit(f"imagens: {nome}: o original está vazio no disco")
        novo = []
        for j, lin in enumerate(img):
            for i in range(hw):
                if preservado(hx + i, y + j):
                    novo.append(orig[j * hw + i])
                else:
                    novo.append(sum(lin[4 * i + k] << (4 * k) for k in range(4)))
        if novo == orig:
            continue
        corpo.append(f"static const uint16_t img_pt_{n}[] = {{ // {nome}")
        for k in range(0, len(novo), 16):
            corpo.append(",".join(f"0x{p:04x}" for p in novo[k:k + 16]) + ",")
        corpo.append("};")
        itens.append(f"    {{{hx}, {y}, {hw}, {h}, 0x{fnv(orig):08x}u, 0x{fnv(novo):08x}u, "
                     f"img_pt_{n}}}, // {nome}")
    txt = ["// Gerado por ferramentas/traducao/imagens.py (do disco: não vai ao git).",
           *corpo,
           "static const Ps2ImagemPt g_imagensPt[] = {", *itens, "};",
           f"#define IMAGENS_PT_N {len(itens)}"]
    (saida / "imagens_pt.h").write_text("\n".join(txt) + "\n", encoding="utf-8")
    print(f"imagens: {len(itens)} retângulo(s)")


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
