#!/usr/bin/env python3
"""trapacas_mapa.c: endereço do PS1 -> variável do port, para as trapaças GameShark (kit 0.14.0,
trapacas_aplica_cb). O SOTN é nativo (sotn-decomp em C): não há RAM do PS1, cada variável fica onde o
compilador do PS2 pôs.

Só as variáveis de ps2/ferramentas/trapacas_vars.txt (layout conferido, sem ponteiro). O endereço e o tamanho
do PS1 vêm do decomp (config/symbols.us*.txt, comentário "size:").

  gerar:    trapacas_mapa.py <pasta do decomp> <saida.c>          (antes de ligar; sai 0 = igual, 10 = mudou)
  conferir: trapacas_mapa.py <pasta do decomp> --conferir <elf> <nm>
            (depois de ligar: cada variável existe no ELF com o mesmo tamanho do PS1; senão sai 1)
"""
import os
import re
import subprocess
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
DEFS = ["config/symbols.us.txt", "config/symbols.us.dra.txt", "config/symbols.us.main.txt"]
RAM_INI, RAM_FIM = 0x80000000, 0x80200000


def nomes():
    n = []
    for l in open(os.path.join(AQUI, "trapacas_vars.txt"), encoding="utf-8"):
        l = l.split("#", 1)[0].strip()
        if l:
            n.append(l.split()[0])
    return n


def simbolos_ps1(base):
    s = {}
    for f in DEFS:
        p = os.path.join(base, f)
        if not os.path.exists(p):
            continue
        for l in open(p, encoding="utf-8"):
            m = re.match(r"\s*(\w+)\s*=\s*0x([0-9A-Fa-f]+)\s*;\s*(?://.*?size:\s*0x([0-9A-Fa-f]+))?", l)
            if m:
                a = int(m.group(2), 16)
                if RAM_INI <= a < RAM_FIM:
                    s.setdefault(m.group(1), (a, int(m.group(3), 16) if m.group(3) else None))
    return s


def entradas(base):
    ps1 = simbolos_ps1(base)
    e = []
    for n in nomes():
        if n not in ps1 or ps1[n][1] is None:
            sys.exit("trapacas_mapa: %s sem endereço ou sem 'size:' em %s" % (n, ", ".join(DEFS)))
        e.append((ps1[n][0] & 0x1FFFFF, ps1[n][1], n))
    e.sort()
    for (a, t, n), (b, _, m) in zip(e, e[1:]):
        if a + t > b:
            sys.exit("trapacas_mapa: %s e %s se sobrepõem no PS1" % (n, m))
    return e


def gerar(base, saida):
    e = entradas(base)
    h = os.path.abspath(os.path.join(AQUI, "..", "psyz_ps2", "ps2_trapacas_mapa.h")).replace("\\", "/")
    txt = ["/* Gerado por ps2/ferramentas/trapacas_mapa.py (ps2_compilar.sh): nao editar.",
           "   Variaveis de trapacas_vars.txt com o endereco do PS1 (trapacas GameShark). */",
           '#include "%s"  /* caminho completo: este .c fica na pasta do build */' % h]
    txt += ["extern unsigned char %s[];" % n for _, _, n in e]
    txt.append("const Ps2MapaTrapaca g_Ps2MapaTrapacas[] = {")
    txt += ["    {0x%06Xu, 0x%Xu, %s}," % (a, t, n) for a, t, n in e]
    if not e:  # C não aceita vetor vazio (revisão)
        txt.append("    {0u, 0u, 0},")
    txt += ["};", "const unsigned g_Ps2MapaTrapacasN = %du;" % len(e), ""]
    novo = "\n".join(txt)
    velho = open(saida, encoding="utf-8").read() if os.path.exists(saida) else None
    if novo == velho:
        return 0
    with open(saida + ".novo", "w", encoding="utf-8") as f:
        f.write(novo)
    os.replace(saida + ".novo", saida)
    print("trapacas_mapa: %d variáveis" % len(e))
    return 10


def conferir(base, elf, nm):
    out = subprocess.run([nm, "-S", "--defined-only", elf], capture_output=True, text=True, check=True).stdout
    ps2 = {}
    for l in out.splitlines():
        p = l.split()
        if len(p) == 4 and p[2] in "BDGS":
            ps2[p[3]] = int(p[1], 16)
    erro = 0
    for a, t, n in entradas(base):
        if n not in ps2:
            print("trapacas_mapa: ERRO: %s não é variável global gravável no ELF" % n)
            erro = 1
        elif ps2[n] != t:
            # igual, não "pelo menos": um campo a mais no meio deslocaria os de depois (revisão)
            print("trapacas_mapa: ERRO: %s tem 0x%X bytes no PS2 e 0x%X no PS1 (layout mudou?)"
                  % (n, ps2[n], t))
            erro = 1
    return erro


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 2:
        sys.exit(gerar(a[0], a[1]))
    if len(a) == 4 and a[1] == "--conferir":
        sys.exit(conferir(a[0], a[2], a[3]))
    sys.exit(__doc__)
