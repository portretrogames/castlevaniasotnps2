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
SUFIXO = r"(?:_[A-Za-z0-9_]+)?"


def ler_segmentos_codigo(yaml):
    """[(start, fim, [ids de arma])] dos segmentos de código do yaml (o
    segmento não tem nome: a arma vem do nome dos subsegmentos w_XXX; o fim é o
    start do segmento seguinte, ou None no último)"""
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
    for g, prox in zip(segs, segs[1:] + [None]):
        g["fim"] = prox["start"] if prox else None
    return [(g["start"], g["fim"], g["ids"]) for g in segs
            if g["start"] is not None and g["ids"]]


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
    for start, _, ids in ler_segmentos_codigo(yaml):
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


def fim_da_imagem(raiz, id_):
    """(endereço do PS1 logo depois do último byte do assembly da arma, .s lidos)"""
    base = os.path.join(raiz, "asm", "us", "weapon")
    arqs = glob.glob(os.path.join(base, "data", "w_%s*.s" % id_))
    arqs = [a for a in arqs if re.match(r"^w_%s%s\.\w+\.s$" % (id_, SUFIXO), os.path.basename(a))]
    for d in ("matchings", "nonmatchings"):
        arqs += glob.glob(os.path.join(base, d, "w_%s" % id_, "*.s"))
    fim = INI_BSS
    for a in sorted(arqs):
        with open(a, encoding="utf-8") as f:
            t = f.read()
        if os.sep + "data" + os.sep not in a:
            # .s de função: só o corpo. Depois do .size da última função vem o
            # enchimento de zeros do slot, desmontado como nop
            t = t.split("\n.size", 1)[0]
        for v in re.findall(r"/\*\s*[0-9A-Fa-f]+\s+(8017[0-9A-Fa-f]{4})\b", t):
            fim = max(fim, int(v, 16) + 4)
    return fim, sorted(arqs)


def relocar_ponteiros(bruto, inicio_img, fim_img, pend, nomes_bss, id_):
    """Ponteiros crus do PS1 no .s do splat ('.word 0x8017XXXX', valor que o
    splat não rotulou por apontar para a .bss da arma) viram rótulos da .bss
    reconstruída (no endereço do PS1). Só valores que já eram número no .s
    original: tabelas de salto (.word .L...) não passam por aqui. Ponteiro para
    dentro da imagem da arma (código/dados/rodata, [inicio_img, fim_img)) é
    erro: precisa de rótulo de verdade. Devolve o texto e os (vram, nome)
    novos para a .bss; nomes_bss (vram -> nome) é atualizado."""
    extra = set()

    def nome_para(a):
        if inicio_img <= a < fim_img:
            sys.exit("armas.py: w_%s: ponteiro cru 0x%08X para dentro da arma "
                     "(código/dados): sem tratamento automático" % (id_, a))
        if a not in nomes_bss:
            nomes_bss[a] = "D_%X_%08X" % (pend, a)  # pend = start do segmento
            extra.add((a, nomes_bss[a]))
        return nomes_bss[a]

    def operando(t):
        m = re.match(r"^0x([0-9A-Fa-f]{8})$", t.strip())
        if not m:
            return t
        a = int(m.group(1), 16)
        if not (INI_BSS <= a < FIM_BSS):
            return t
        return " " + nome_para(a)

    def linha(m):
        ops = m.group(2).split(",")
        return m.group(1) + ",".join(operando(o) for o in ops)

    # '.word' depois do comentário de endereço do splat; operandos até o fim
    texto = re.sub(r"^(\s*(?:/\*.*?\*/\s*)?\.word\s)([^\n#]*)", linha, bruto, flags=re.M)
    return texto, extra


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
    segs_codigo = ler_segmentos_codigo(yaml)
    deps = [yaml] + deps_bss
    ids = []
    total_bss = 0
    n_bss = 0
    for id_ in sorted(set(armas) | set(bss)):
        definidos = set()
        partes = []
        # imagem da arma no PS1: de 0x8017A000 até o último byte que aparece no
        # assembly dela (dados, rodata e o .s de referência de cada função em
        # matchings/nonmatchings); a .bss vem depois. O segmento do yaml não
        # serve: ele ocupa o slot inteiro, com a .bss dentro do enchimento.
        seg_start = next((st for st, _, ids_seg in segs_codigo if id_ in ids_seg), None)
        inicio_img = INI_BSS
        fim_img, arqs_img = fim_da_imagem(raiz, id_)
        deps += arqs_img
        nomes_bss = {v: n for v, n in bss.get(id_, ())}
        extra = set()
        for nome, tipo in armas.get(id_, []):
            s = os.path.join(raiz, "asm", "us", "weapon", "data", "%s.%s.s" % (nome, tipo))
            if not os.path.isfile(s):
                sys.exit("armas.py: falta %s (segmento '%s' %s de w_%s no yaml); "
                         "rode o splat: ferramentas/ps2_compilar.sh" % (s, tipo, nome, id_))
            deps.append(s)
            with open(s, encoding="utf-8") as f:
                bruto = f.read()
            if seg_start is None:
                sys.exit("armas.py: w_%s sem segmento de código no yaml" % id_)
            bruto, novos = relocar_ponteiros(bruto, inicio_img, fim_img, seg_start,
                                             nomes_bss, id_)
            extra |= novos
            conv = converter_dados(bruto)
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
        # ponteiros crus dos dados (ex.: w_023, Herald Shield: 16 ponteiros para
        # vetores na .bss) ganharam rótulo novo: entram na .bss reconstruída
        pend = sorted(set(x for x in bss.get(id_, ()) if x[1] not in definidos) | extra)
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
