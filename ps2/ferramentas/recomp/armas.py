#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Dados em assembly das armas (w_000 a w_058) para o EE do PS2.

Uso: armas.py <raiz do sotn-decomp> <pasta de saída>

No config/splat.us.weapon.yaml, segmento com tipo SEM ponto (data, rodata, bss)
é assembly; com ponto (.data) é C. Para cada arma que tenha segmentos assim,
converte os asm/us/weapon/data/<nome>.<tipo>.s (gerados pelo splat) com o
converter_dados do recomp.py e grava <saída>/dados_w_XXX.s.

Também grava:
  armas.txt  ids (XXX) das armas que têm dados, um por linha
  deps.txt   os .s lidos, sem repetir (e o undefined_syms_auto) (o CMake reconfigura se mudarem)

As variáveis .bss (extern no C, fora dos dados do splat) vêm do
undefined_syms_auto: símbolos D_<start>_<vram> com vram depois do fim do
arma que nenhum .s de dados da arma define viram uma seção .bss: de (menor & ~7)
endereço até 0x8017D000 (início da outra mão), com todos os símbolos no lugar.

O mesmo dados_w_XXX.s entra nas duas mãos (w0_XXX e w1_XXX): os rótulos são
simbólicos e cada overlay esconde seus globais no ELF, então o endereço do
PS1 não importa.
"""
import glob
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recomp import converter_dados, gravar, ler_yaml_segmentos  # noqa: E402

TIPOS_ASM = ("data", "rodata", "bss")


INI_BSS = 0x8017A000  # início da região da arma no PS1
FIM_BSS = 0x8017D000

# nome de segmento/arquivo da arma: w_XXX ou w_XXX_sufixo (ex.: w_001_001)
SUFIXO = r"(?:_[A-Za-z0-9]+)?"


def ler_segmentos_codigo(yaml):
    """[(start, [ids de arma])] dos segmentos de código do yaml (o segmento
    não tem nome: a arma vem do nome dos subsegmentos w_XXX)"""
    segs = []
    with open(yaml, encoding="utf-8") as f:
        linhas = f.readlines()
    for l in linhas:
        if re.match(r"^  - (?:type|name):", l):
            segs.append({"start": None, "ids": []})
            continue
        m = re.match(r"^    (start):\s*(0x[0-9A-Fa-f]+|\d+)", l)
        if m and segs:
            segs[-1][m.group(1)] = int(m.group(2), 0)
            continue
        m = re.match(r"^\s*-\s*\[\s*0x[0-9A-Fa-f]+\s*,\s*[\w.]+\s*,\s*w_(\d{3})" + SUFIXO + r"\s*\]", l)
        if m and segs and m.group(1) not in segs[-1]["ids"]:
            segs[-1]["ids"].append(m.group(1))
    return [(g["start"], g["ids"]) for g in segs if g["start"] is not None and g["ids"]]


def bss_por_arma(raiz, yaml):
    """id -> {(vram, nome)}: todos os D_<início do segmento>_<vram> da arma"""
    cfg = "build/us/config/undefined_syms_auto.us.weapon.txt"
    with open(yaml, encoding="utf-8") as f:
        linhas = f.readlines()
    for l in linhas:
        m = re.match(r"^\s*undefined_syms_auto_path:\s*(\S+)", l)
        if m:
            cfg = m.group(1)
            break
    caminho = os.path.join(raiz, cfg)
    if not os.path.isfile(caminho):
        sys.exit("armas.py: falta %s (undefined_syms_auto das armas); "
                 "rode o splat das armas: ferramentas/ps2_compilar.sh" % caminho)
    syms = {}
    with open(caminho, encoding="utf-8") as f:
        linhas = f.readlines()
    for l in linhas:
        m = re.match(r"^(D_([0-9A-Fa-f]+)_([0-9A-Fa-f]{8}))\s*=\s*0x[0-9A-Fa-f]+\s*;", l)
        if m:
            syms.setdefault(int(m.group(2), 16), set()).add((int(m.group(3), 16), m.group(1)))
    r = {}
    for start, ids in ler_segmentos_codigo(yaml):
        for id_ in ids:
            r.setdefault(id_, set()).update(syms.get(start, ()))
    return r, [caminho]


def gerar_bss(lista):
    """seção .bss do PS1: de (menor endereço & ~7) até 0x8017D000; (texto, bytes)"""
    if lista[0][0] < INI_BSS:
        sys.exit("armas.py: símbolo .bss abaixo de 0x%08X: %s" % (INI_BSS, lista[0][1]))
    if lista[-1][0] >= FIM_BSS:
        sys.exit("armas.py: símbolo .bss além de 0x%08X: %s" % (FIM_BSS, lista[-1][1]))
    # a base mantém a fase de 8 bytes do PS1 (o .balign 8 não desloca nada);
    # o .space antes do primeiro símbolo cobre a diferença
    base = lista[0][0] & ~7
    out = ["    .section .bss", "    .balign 8"]
    pos = base
    for vram, nome in lista:
        if vram > pos:
            out.append("    .space 0x%X" % (vram - pos))
        out.append(".globl %s\n%s:" % (nome, nome))
        pos = vram
    out.append("    .space 0x%X" % (FIM_BSS - pos))
    return "\n".join(out), FIM_BSS - base


def relocar_ponteiros(partes, rotulos, fim_dados, pend, id_):
    """troca '.word 0x8017XXXX' da região da arma por rótulos; devolve
    (partes, {(vram, nome)} novos para a .bss)"""
    extra = set()
    if not rotulos:
        return partes, extra
    prefixo = re.match(r"^(D_[0-9A-F]+_)", rotulos[0][1])
    bss_nomes = {v: n for v, n in pend}

    def nome_para(a):
        # dentro dos dados: o rótulo mais perto abaixo (+ deslocamento)
        if rotulos[0][0] <= a < fim_dados:
            base = max((v, n) for v, n in rotulos if v <= a)
            return base[1] if base[0] == a else "%s + 0x%X" % (base[1], a - base[0])
        if a in bss_nomes:
            return bss_nomes[a]
        if not prefixo:
            sys.exit("armas.py: w_%s: ponteiro 0x%08X sem rótulo e sem prefixo" % (id_, a))
        n = "%s%08X" % (prefixo.group(1), a)
        extra.add((a, n))
        bss_nomes[a] = n
        return n

    def troca(m):
        a = int(m.group(1), 16)
        if not (INI_BSS <= a < FIM_BSS):
            return m.group(0)
        return ".word %s" % nome_para(a)

    return [re.sub(r"\.word 0x([0-9A-Fa-f]{8})\b", troca, p) for p in partes], extra


def main():
    if len(sys.argv) != 3:
        sys.exit("uso: armas.py <raiz do sotn-decomp> <pasta de saída>")
    raiz, saida = sys.argv[1:3]
    yaml = os.path.join(raiz, "config", "splat.us.weapon.yaml")
    if not os.path.isfile(yaml):
        sys.exit("armas.py: yaml do splat não encontrado: " + yaml)
    os.makedirs(saida, exist_ok=True)

    # id da arma -> [(nome, tipo)] na ordem do yaml (ordem de endereço)
    # o nome pode ter sufixo (w_001_001): o id é o número depois de w_
    armas = {}
    for _, tipo, nome in ler_yaml_segmentos(yaml):
        if tipo not in TIPOS_ASM or not nome:
            continue
        m = re.match(r"^w_(\d{3})" + SUFIXO + "$", nome)
        if m:
            armas.setdefault(m.group(1), []).append((nome, tipo))

    bss, deps_bss = bss_por_arma(raiz, yaml)
    deps = [yaml] + deps_bss
    ids = []
    total_bss = 0
    n_bss = 0
    for id_ in sorted(set(armas) | set(bss)):
        definidos = set()
        partes = []
        rotulos = []  # (vram, nome) dos rótulos dos dados da arma (comentário do splat)
        fim_dados = 0  # endereço do PS1 logo depois do último dado
        for nome, tipo in armas.get(id_, []):
            s = os.path.join(raiz, "asm", "us", "weapon", "data", "%s.%s.s" % (nome, tipo))
            if not os.path.isfile(s):
                sys.exit("armas.py: falta %s (segmento '%s' %s de w_%s no yaml); "
                         "rode o splat: ferramentas/ps2_compilar.sh" % (s, tipo, nome, id_))
            deps.append(s)
            with open(s, encoding="utf-8") as f:
                bruto = f.read()
            conv = converter_dados(bruto)
            for v in re.findall(r"/\*\s*[0-9A-F]+\s+([0-9A-F]{8})\s", bruto):
                fim_dados = max(fim_dados, int(v, 16) + 4)  # .word/.byte: até 4 bytes
            rotulos += [(int(v, 16), n) for n, v in re.findall(
                r"^\s*(?:glabel|dlabel)\s+(\S+)\s*\n\s*/\*\s*[0-9A-F]+\s+([0-9A-F]{8})\b", bruto, re.M)]
            definidos.update(re.findall(r"^\.globl (\S+)", conv, re.M))
            partes.append("# %s.%s.s\n%s\n" % (nome, tipo, conv))
        # .bss: o que o splat não definiu em nenhum .s da arma (fica depois do fim
        # dos dados); o bloco vai do menor desses até o fim da região da arma
        # (inclui os .s que o C puxa por INCLUDE_RODATA: também definem rótulos)
        for f in sorted(glob.glob(os.path.join(raiz, "asm", "us", "weapon", "data", "w_%s*.s" % id_))):
            if re.match(r"^w_%s%s\.\w+\.s$" % (id_, SUFIXO), os.path.basename(f)):
                deps.append(f)
                with open(f, encoding="utf-8") as fs:
                    definidos.update(re.findall(r"^(?:glabel|dlabel|jlabel)\s+(\S+)",
                                                fs.read(), re.M))
        pend = set(x for x in bss.get(id_, ()) if x[1] not in definidos)
        # Ponteiros crus do PS1 nos dados (.word 0x8017XXXX): o splat não acha
        # rótulo para endereços da .bss da arma (ex.: w_023, Herald Shield: 16
        # ponteiros para vetores na .bss). Viram referências a rótulos: dentro
        # dos dados, rótulo + deslocamento; depois deles, um rótulo novo na
        # .bss reconstruída (no endereço do PS1, como os outros).
        partes, extra = relocar_ponteiros(partes, sorted(rotulos), fim_dados, pend, id_)
        pend = sorted(pend | extra)
        if pend:
            texto, n = gerar_bss(pend)
            partes.append("# .bss (layout do PS1)\n" + texto + "\n")
            total_bss += n
            n_bss += 1
        if not partes:
            continue  # arma toda em C: nada a juntar
        gravar(os.path.join(saida, "dados_w_%s.s" % id_),
               "# Gerado por armas.py. Não editar.\n" + "\n".join(partes))
        ids.append(id_)

    gravar(os.path.join(saida, "armas.txt"), "".join(i + "\n" for i in ids))
    gravar(os.path.join(saida, "deps.txt"), "".join(d + "\n" for d in dict.fromkeys(deps)))
    print("%d armas com dados em assembly ou .bss, %d com .bss (%d bytes)" % (len(ids), n_bss, total_bss))


if __name__ == "__main__":
    main()
