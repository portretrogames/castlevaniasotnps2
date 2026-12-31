#!/usr/bin/env python3
# Confere ps2/traducao/pt-br/textos.tsv (docs/TRADUCAO.md) contra o código do
# sotn-decomp: cada inglês existe? cada português só usa letras que a fonte
# dele tem? cabe? Roda antes do build com TRADUCAO=1 (o ps2_compilar.sh chama).
# Também mede cada texto em pontos, com a mesma conta do jogo e a fonte 12x16
# do port, contra a caixa onde ele é desenhado (CAIXAS/LETRAS): passou = erro.
#   python3 ferramentas/traducao/conferir.py [--avisos]
# Sai com 1 se houver erro (letra que não existe na fonte, inglês repetido com
# duas traduções); os avisos (mais comprido que o inglês, inglês que não está no
# código) só aparecem com --avisos.
import re
import sys
import unicodedata
from pathlib import Path

AQUI = Path(__file__).resolve().parents[2]  # Codigo/
DECOMP = AQUI / "referencia/sotn-decomp"
TSV = AQUI / "ps2/traducao/pt-br/textos.tsv"
PT = "áàâãéêíóôõúçüÁÀÂÃÉÊÍÓÔÕÚÇºª"
# fonte 8x8 americana (TABLE do sotn_str): ASCII que ela tem
ASCII_8X8 = set(" !'#$%&()+,-./0123456789:=?ABCDEFGHIJKLMNOPQRSTUVWXYZ[]_"
                "abcdefghijklmnopqrstuvwxyz~")
LIMITE_12X16 = 31  # a caixa de descrição (letras proporcionais)
LIMITE_LINHA = 28  # cada linha do bestiário (texto com @)


KROM = DECOMP / "tools/psyz/psyz/src/psyz/krom_font.h"  # a fonte livre do port
# Caixas da fonte 12x16, em pontos, por seção do textos.tsv (começo do título)
CAIXAS = {
    "Magias": (148, 288),     # nome (src/dra/menu.c: 28 até o comando em 176), descrição
    "Relíquias": (120, 288),  # nome (textura e recorte de 0x78), descrição
    "Menu Sistema": (288,),
    "Tela de arquivos": (208,),  # GFX_UNK_15 (src/st/sel/select.c)
    "Bibliotecário": (240,),     # dicas e músicas; a ficha dos inimigos é CAIXA_FICHA
}
CAIXA_ITEM = 288  # descrição de item no menu (func_800F99B8)
CAIXA_FICHA = 216  # ficha do inimigo (FichaTexto em src/st/lib/e_shop.c)
CAIXA_LOJA = 232  # a mesma descrição na loja: só os itens que ela vende
# Letras 8x8 que cabem (8 pontos cada) onde o padrão da seção não vale
LETRAS = {
    "HEART": 7, "STATUS": 7, "POISON": 8, "STONE": 8, "CURSE": 8, "GOOD": 8, "LEVEL": 5,
    "ROOMS": 7, "KILLS": 7, "TIME": 4 + 1, "EXP": 6, "NEXT": 6, "GOLD": 6,
    "STR": 3, "CON": 3, "INT": 3, "LCK": 3,
    # menu principal (caixa de 92 pontos) e Sistema (cursor de 128)
    "Equip": 11, "Spells": 11, "Relics": 11, "System": 11, "Familiars": 11,
    "Button settings": 15, "Cloak lining": 15, "Cloak color": 15, "Window color": 15,
    "Time attack": 15, "Sound": 15,
    # botões (cursor de 84), forro (65), som (57), cor da capa
    "Right hand": 10, "Left hand": 10, " Left hand": 10, "Jump": 10, "Special": 10,
    "Wolf": 7, "Mist": 10, "Bat": 7, "Reverse": 7, "Normal": 7, "Stereo": 6, "Mono": 6,
    "Lining": 8, "Exterior": 8,
    "   Head": 10, "   Body": 10, "   Cloak": 10, "   Other": 10,  # até o ícone (94)
    "Ghost": 8, "Faerie": 8, "Demon": 8, "Sword": 8,               # familiares
    # ordem dos itens (caixa de 77)
    "S.sword": 9, "Throw 1": 9, "Throw 2": 9, "Fist": 9, "Club": 9, "Two-hand": 9,
    "Food": 9, "Bomb": 9, "Shield": 9, "Medicine": 9,
    # cartão ruim na tela de arquivos (74 pontos) e loja
    "Not for-": 9, "matted": 9, "Error": 6, "Number": 7, "Equipped": 8, "Not equipped": 12,
    "Exp": 3, "LV": 2, "No.": 2,
}
# Menu da loja (D_us_80181310, D_us_80181528 em src/st/lib/e_shop.c): a 8x8 lida
# direto pelo byte ASCII, sem o sotn_str; letra com acento sai trocada
MENU_LOJA = {"Buy item": 8, "Sell gem": 8, "Tactics": 8, "Enemy list": 9,
             "Sound test": 9, "Exit": 7, "ATT": 3, "DEF": 3}
LETRAS_SECAO = {"Recordes": 28, "Armas": 14, "Armaduras": 14, "Bestiário": 15}
FAIXAS = [(0x8140, 0x817E), (0x8180, 0x81AC), (0x81B8, 0x81BF), (0x81C8, 0x81CE),
          (0x81DA, 0x81E8), (0x81F0, 0x81F7), (0x81FC, 0x81FC), (0x824F, 0x8258),
          (0x8260, 0x8279), (0x8281, 0x829A)]  # ordem dos símbolos no krom_font.h


class Medidor:
    """Largura de um texto 12x16: a conta de func_80106A28 (16 -> 12 pontos) e
    func_800F99B8 (letra encostada à esquerda, avanço em pares de pontos)."""

    def __init__(self):
        h = KROM.read_text(encoding="utf-8", errors="replace")
        h = h[h.index("krom_font["):]
        h = h[h.index("{"):]
        self.fonte = bytes(int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{2}\b", h))
        self.pronto = {}

    def letra(self, sj):
        """(avanço em pares, tinta em pontos) do símbolo Shift-JIS."""
        if sj in self.pronto:
            return self.pronto[sj]
        i = 0
        for a, b in FAIXAS:
            if a <= sj <= b:
                i += sj - a
                break
            i += b - a + 1
        else:
            return (6, 12)  # fora da fonte livre: conta a largura toda
        g = self.fonte[i * 30:i * 30 + 30]
        linhas = []
        for r in range(15):
            px = []
            for by in g[2 * r:2 * r + 2]:
                for q in (by >> 4, by & 15):
                    a, b, c, d = [(q >> k) & 1 for k in (3, 2, 1, 0)]
                    px += [a or b, b or c, c or d]
            linhas.append(px)
        if not any(map(any, linhas)):
            return (3, 0)
        while not any(l[0] or l[1] for l in linhas):
            linhas = [l[2:] + [0, 0] for l in linhas]
        tinta = 1 + max(p for l in linhas for p in range(12) if l[p])
        par = (tinta - 1) // 2
        avanco = par + (1 if any(l[2 * par + 1] for l in linhas) else 0)
        self.pronto[sj] = (min(avanco + 1, 6), tinta)
        return self.pronto[sj]

    def texto(self, t):
        t = "".join(c for c in unicodedata.normalize("NFD", t) if not unicodedata.combining(c))
        x = fim = 0
        for c in t.replace("””", "”").replace("ª", "a").replace("º", "o"):
            if c in " \u3000":
                x += 3
                continue
            sj = (ord(c) + 0x8220 if "a" <= c <= "z" else ord(c) + 0x821F if "A" <= c <= "Z"
                  else int.from_bytes(c.encode("shift_jis", "replace"), "big"))
            av, tinta = self.letra(sj)
            fim = 2 * x + tinta
            x += av
        return fim


def ficha_cabe(med, texto):
    """A mesma escolha do FichaTexto (e_shop.c): como está, ou com a quebra em
    outro espaço, em duas linhas. (O último recurso do jogo, espaço curto, não
    conta: fica apertado.)"""
    def ok(linhas):
        return len(linhas) <= 2 and all(med.texto(p) <= CAIXA_FICHA for p in linhas)
    palavras = texto.replace("@", " ").split()
    return ok(texto.split("@")) or any(
        ok([" ".join(palavras[:i]), " ".join(palavras[i:])]) for i in range(1, len(palavras)))


def fichas():
    """Descrições (inglês) da ficha dos inimigos."""
    t = (DECOMP / "src/st/lib/e_shop.c").read_text(encoding="utf-8", errors="replace")
    t = t[t.index("D_us_80180FB4[] = {"):]
    return set(re.findall(r'"((?:[^"\\]|\\.)*)"', t[:t.index("};")]))


def vendidos():
    """Nomes (inglês, minúsculas) dos itens que o Bibliotecário vende ou compra."""
    t = (DECOMP / "src/st/lib/e_shop.c").read_text(encoding="utf-8", errors="replace")
    return {re.sub(r"[^a-z0-9]", "", m.lower()) for m in
            re.findall(r"INVENTORY_(?:HAND|HEAD|BODY|CAPE|ACCESSORY),.*?ITEM_(\w+)", t)}


def literais():
    """Textos do C: os _S() (8x8) e os outros (12x16, Shift-JIS)."""
    s8, s16 = set(), set()
    rx_s = re.compile(r'_S\(\s*"((?:[^"\\]|\\.)*)"\s*\)')
    # par na mesma linha: o sotn_str troca linha a linha
    rx_par = re.compile(r'_S\(\s*"((?:[^"\\]|\\.)*)"\s*\)[ \t]*,[ \t]*_S\(\s*"((?:[^"\\]|\\.)*)"\s*\)')
    rx_lit = re.compile(r'"((?:[^"\\]|\\.)*)"')
    pares, g16 = set(), set()
    rx_g16 = re.compile(r'DrawString16x16\(\s*"((?:[^"\\]|\\.)*)"')
    for f in list((DECOMP / "src").rglob("*.c")) + list((DECOMP / "src").rglob("*.h")):
        if "psp" in f.name or "/pc/" in str(f):
            continue
        t = f.read_text(encoding="utf-8", errors="replace")
        for m in rx_s.finditer(t):
            s8.add(m.group(1))
        for m in rx_g16.finditer(t):
            g16.add(m.group(1))
        for m in rx_par.finditer(t):
            pares.add(m.group(1) + "|" + m.group(2))
        sem_s = rx_s.sub("", t)  # os literais fora de _S()
        for m in rx_lit.finditer(sem_s):
            v = m.group(1)
            if v.startswith("\\x"):  # descrição gerada pelo sotn-assets
                try:
                    b = bytes(int(h, 16) for h in re.findall(r"\\x([0-9A-Fa-f]{2})", v))
                    s16.add(b.decode("shift_jis"))
                except (UnicodeDecodeError, ValueError):
                    pass
            else:
                s16.add(v)
    return s8, s16, pares, g16


def main():
    avisos = "--avisos" in sys.argv
    s8, s16, pares, g16 = literais()
    tab, erros, av = {}, [], []
    med, loja, secao, anterior, nomes = Medidor(), vendidos(), "", "", 0
    inimigos = fichas()
    for n, lin in enumerate(TSV.read_text(encoding="utf-8").split("\n"), 1):
        if lin.startswith("# ----"):
            secao, anterior, nomes = lin[7:], "", 0
        if not lin.strip() or lin.startswith("#"):
            continue
        if "\t" not in lin:
            erros.append(f"{n}: sem TAB: {lin!r}")
            continue
        en, pt = lin.split("\t", 1)
        if en in tab and tab[en] != pt:
            erros.append(f"{n}: {en!r} traduzido de dois jeitos")
        tab[en] = pt
        if not pt:
            continue
        if "|" in en:
            fonte = "8x8"
            if en not in pares:
                av.append(f"{n}: par {en!r} não está no código")
            partes = pt.split("|")
            if len(partes) != 2:
                erros.append(f"{n}: par sem as duas partes: {pt!r}")
            for p in partes:
                if len(p) > 12:
                    av.append(f"{n}: linha da área com mais de 12 letras: {p!r}")
            texto = pt.replace("|", "")
        else:
            texto = pt
            fontes = (["8x8"] if en in s8 else []) + (["12x16"] if en in s16 else [])
            if not fontes:
                av.append(f"{n}: {en!r} não está no código (confira o inglês)")
                fontes = ["8x8", "12x16"]  # confere as letras assim mesmo
        if "|" in en:
            fontes = ["8x8"]
        if en in g16:
            # letras góticas 16x16 da tela de arquivos (sel/utils.c D_8018046C):
            # só a-z & ! - . ' e espaço; "?" é o Ã (ferramentas/traducao/imagens.py)
            fontes = []
            ruins = {c for c in texto if c not in "abcdefghijklmnopqrstuvwxyz&!-.'? "}
            if ruins:
                erros.append(f"{n}: letra sem lugar nas góticas 16x16 {sorted(ruins)}: {pt!r}")
        if en in MENU_LOJA:
            if not pt.isascii():
                erros.append(f"{n}: o menu da loja não aceita acento: {pt!r}")
            if len(pt) > MENU_LOJA[en]:
                erros.append(f"{n}: não cabe no menu da loja ({len(pt)} letras, cabem "
                             f"{MENU_LOJA[en]}): {pt!r}")
        chave = next((k for k in CAIXAS if secao.startswith(k)), None)
        if "8x8" in fontes and "|" not in en:
            cabe = LETRAS.get(en) or next(
                (v for k, v in LETRAS_SECAO.items() if secao.startswith(k)), None)
            if en in s16 and en not in s8:
                cabe = None
            if cabe and len(pt) > cabe:
                erros.append(f"{n}: 8x8 não cabe ({len(pt)} letras, cabem {cabe}): {pt!r}")
        if "12x16" in fontes and en != "Obtained ":
            if chave:
                caixas = CAIXAS[chave]
                if en.startswith("１ of ５"):  # descrição com duas grafias em inglês
                    nomes = 1
                caixa = caixas[nomes % len(caixas)]
                nomes += 1
            elif secao.startswith(("Armas", "Armaduras")):
                nome = re.sub(r"[^a-z0-9]", "", anterior.lower())
                caixa = CAIXA_LOJA if nome in loja else CAIXA_ITEM
            else:
                caixa = None
            if en in inimigos:
                caixa = None
                if not ficha_cabe(med, pt):
                    erros.append(f"{n}: não cabe na ficha do inimigo (2 linhas de "
                                 f"{CAIXA_FICHA} pontos): {pt!r}")
            for parte in pt.split("@"):
                if caixa and med.texto(parte) > caixa:
                    erros.append(f"{n}: 12x16 não cabe ({med.texto(parte)} pontos, cabem "
                                 f"{caixa}): {parte!r}")
        anterior = en
        if "8x8" in fontes:
            ruins = {c for c in texto if c not in ASCII_8X8 and c not in PT}
            if ruins:
                erros.append(f"{n}: letra sem lugar na fonte 8x8 {sorted(ruins)}: {pt!r}")
            if "|" not in en and len(pt) > max(len(en), 14):
                av.append(f"{n}: 8x8 mais comprido ({len(pt)} > {len(en)}): {pt!r}")
        if "12x16" in fontes:
            ruins = set()
            for c in texto:
                if c in PT or c in " @" or ("a" <= c.lower() <= "z" and c.isascii()):
                    continue
                if c.isascii():
                    ruins.add(c)
                    continue
                try:
                    b = c.encode("shift_jis")
                except UnicodeEncodeError:
                    b = b""
                # o desenho lê 2 bytes; 0x5C no 2º byte vira escape no C
                if len(b) != 2 or b[1] == 0x5C:
                    ruins.add(c)
            if ruins:
                erros.append(f"{n}: na fonte 12x16 use sinal largo (，．’！？１２３) em vez de "
                             f"{sorted(ruins)}: {pt!r}")
            # @ = nova linha (bestiário do Bibliotecário)
            for parte in pt.split("@"):
                lim = LIMITE_LINHA if "@" in pt else max(len(en), LIMITE_12X16)
                if len(parte) > lim:
                    av.append(f"{n}: 12x16 comprido ({len(parte)} > {lim}): {parte!r}")
    for e in erros:
        print("ERRO", e)
    for a in av:
        # "não está no código" sempre aparece: inglês errado = texto sem tradução
        if avisos or "não está no código" in a:
            print("aviso", a)
    print(f"textos.tsv: {len(tab)} textos, {len(erros)} erro(s), {len(av)} aviso(s)")
    return 1 if erros else 0


if __name__ == "__main__":
    sys.exit(main())
