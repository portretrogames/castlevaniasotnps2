#!/usr/bin/env python3
# Letras acentuadas da fonte 8x8 do port (tradução PT-BR, docs/TRADUCAO.md).
# A mesma tabela está em ps2/psyz_ps2/ps2_fonte_pt.c (o desenho) e no sotn_str
# (patch do decomp, fn pt_index: textos _S("...") do C). Aqui: os scripts das
# cenas (cutscene_script*.yaml), onde o byte do texto é a célula + 0x20.
#
# Uso como módulo: celula('é') -> 0xB5; linhas_cena('Você!') -> linhas YAML
# Uso direto:      python3 pt8x8.py "Você não devia estar aqui!"   (mostra as linhas)

PT = "áàâãéêíóôõúçüÁÀÂÃÉÊÍÓÔÕÚÇºª"
PRIMEIRA = 0xB1


def celula(c):
    """Célula da fonte 8x8 de uma letra acentuada (None se não for uma delas)."""
    i = PT.find(c)
    return None if i < 0 else PRIMEIRA + i


def _aspas(t):
    """Escalar YAML entre aspas duplas (aspas e barra escapadas)."""
    return '"' + t.replace("\\", "\\\\").replace('"', '\\"') + '"'


def linhas_cena(texto, recuo="  "):
    """Um texto das cenas em linhas [TEXT, ...] / [BYTE, 0x..] do YAML."""
    linhas, trecho = [], ""
    for c in texto:
        cel = celula(c)
        if cel is None:
            if ord(c) >= 0x80 or ord(c) < 0x20:
                raise ValueError(f"letra sem lugar na fonte 8x8: {c!r} em {texto!r}")
            trecho += c
            continue
        if trecho:
            linhas.append(f"{recuo}- [TEXT, {_aspas(trecho)}]")
            trecho = ""
        linhas.append(f"{recuo}- [BYTE, 0x{cel + 0x20:02x}]")
    if trecho:
        linhas.append(f"{recuo}- [TEXT, {_aspas(trecho)}]")
    return linhas


if __name__ == "__main__":
    import sys
    for t in sys.argv[1:]:
        print("\n".join(linhas_cena(t)))
