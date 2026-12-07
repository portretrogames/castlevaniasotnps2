#!/usr/bin/env python3
# Confere ps2/traducao/pt-br/textos.tsv (docs/TRADUCAO.md) contra o código do
# sotn-decomp: cada inglês existe? cada português só usa letras que a fonte
# dele tem? cabe? Roda antes do build com TRADUCAO=1 (o ps2_compilar.sh chama).
#   python3 ferramentas/traducao/conferir.py [--avisos]
# Sai com 1 se houver erro (letra que não existe na fonte, inglês repetido com
# duas traduções); os avisos (mais comprido que o inglês, inglês que não está no
# código) só aparecem com --avisos.
import re
import sys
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
    for n, lin in enumerate(TSV.read_text(encoding="utf-8").split("\n"), 1):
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
