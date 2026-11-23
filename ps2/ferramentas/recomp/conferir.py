#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Depois do build: para cada símbolo que o código recompilado de um overlay
# usa e que não existe no port com o nome do PS1, mostra em qual símbolo o
# runtime vai cair (rc_apelido: o mais perto abaixo, no endereço do PS1) e a
# distância. Distância grande ou base estranha = conferir à mão.
#
# Uso: conferir.py <nm> <ELF final> <overlay>_r.o <rc_overlay.c>
import re
import subprocess
import sys


def simbolos(nm, arq, so_definidos=True):
    r = set()
    for l in subprocess.run([nm, arq], capture_output=True, text=True).stdout.splitlines():
        p = l.split()
        if len(p) == 3 and p[1] not in "Uuw" and so_definidos:
            r.add(p[2])
        elif len(p) == 2 and not so_definidos and p[0] in "wv":
            r.add(p[1])
    return r


def main():
    nm, elf, ovl, rc = sys.argv[1:5]
    existem = simbolos(nm, elf) | simbolos(nm, ovl)
    fracos = simbolos(nm, ovl, False)
    texto = open(rc, encoding="utf-8").read()
    ruins = 0
    for m in re.finditer(r"static const RcCandidato c_(\w+)\[\] = \{(.*?)\};", texto):
        nome, lista = m.group(1), m.group(2)
        if nome in existem or nome not in fracos:
            continue
        end = int(re.search(r'rc_apelido\("%s", (0x[0-9A-F]+)u' % nome, texto).group(1), 16)
        cands = [(a, k[4:] if k.startswith("RCS_") else k) for a, k in re.findall(r"\{(0x[0-9A-F]+)u, (\w+)\}", lista)]
        base = next(((int(a, 16), k) for a, k in cands if k in existem), None)
        if base is None:
            print("SEM BASE  %-28s 0x%08X" % (nome, end))
            ruins += 1
        else:
            d = end - base[0]
            print("%-9s %-28s = %s + 0x%X" % ("CONFERIR" if d >= 0x1000 else "", nome, base[1], d))
    # funções C chamadas pelo código traduzido: têm de ser globais (uma
    # static do .c do overlay vira NULL no símbolo fraco)
    globais = set()
    for arq in (elf, ovl):
        for l in subprocess.run([nm, arq], capture_output=True, text=True).stdout.splitlines():
            p = l.split()
            if len(p) == 3 and p[1].isupper() and p[1] != "U":
                globais.add(p[2])
    nat = set(re.findall(r"rc_nativa\(\(const void\*\)\(?(?:\(u8\*\))?RCS_(\w+)", texto))
    for n in sorted(nat - globais):
        print("SEM FUNÇÃO %s (static no .c? ponte em apelidos.txt)" % n)
        ruins += 1
    sys.exit(1 if ruins else 0)


if __name__ == "__main__":
    main()
