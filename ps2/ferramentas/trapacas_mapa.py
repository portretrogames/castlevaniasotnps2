#!/usr/bin/env python3
"""Gera trapacas_mapa.c: endereço do PS1 -> variável do port, para as trapaças GameShark (kit 0.14.0,
trapacas_aplica_cb). O SOTN é nativo (sotn-decomp em C): não há RAM do PS1, cada variável fica onde o
compilador do PS2 pôs. A tabela liga cada símbolo global do decomp (config/symbols.us*.txt, com o endereço do
PS1) ao símbolo de mesmo nome no ELF do PS2.

Tamanho de cada entrada: o do PS1 (comentário "size:" do decomp, ou a distância até o próximo símbolo do PS1),
nunca maior que o do PS2 (nm -S do ELF): escrever além da variável do PS2 estragaria a vizinha.

Sem o ELF (primeiro build), a tabela sai vazia; o ps2_compilar.sh roda de novo com o ELF e religa só se mudou.

Uso: trapacas_mapa.py <pasta do decomp> <saida.c> [<sotn.elf> <nm>]
"""
import os
import re
import subprocess
import sys

DEFS = ["config/symbols.us.txt", "config/symbols.us.dra.txt", "config/symbols.us.main.txt"]
RAM_INI, RAM_FIM = 0x80000000, 0x80200000
MAX_TAM = 0x10000  # entrada maior que isso não é variável de jogo (buffers, VRAM de mentira)


def simbolos_ps1(base):
    s = {}
    for f in DEFS:
        try:
            linhas = open(base + "/" + f, encoding="utf-8")
        except FileNotFoundError:
            continue
        for l in linhas:
            m = re.match(r"\s*(\w+)\s*=\s*0x([0-9A-Fa-f]+)\s*;\s*(?://.*?size:\s*0x([0-9A-Fa-f]+))?", l)
            if m:
                a = int(m.group(2), 16)
                if RAM_INI <= a < RAM_FIM:
                    s.setdefault(m.group(1), (a, int(m.group(3), 16) if m.group(3) else None))
    return s


def simbolos_ps2(elf, nm):
    out = subprocess.run([nm, "-S", "--defined-only", elf], capture_output=True, text=True, check=True).stdout
    s = {}
    for l in out.splitlines():
        p = l.split()
        # só globais com dados graváveis (B/D/G/S); local não dá para referenciar, R é só leitura
        if len(p) == 4 and p[2] in "BDGS":
            s[p[3]] = int(p[1], 16)
    return s


def main():
    if len(sys.argv) not in (3, 5):
        sys.exit(__doc__)
    base, saida = sys.argv[1], sys.argv[2]
    ps1 = simbolos_ps1(base)
    ps2 = simbolos_ps2(sys.argv[3], sys.argv[4]) if len(sys.argv) == 5 else {}
    ordem = sorted((a, n) for n, (a, _) in ps1.items())
    proximo = {n: (ordem[i + 1][0] if i + 1 < len(ordem) else RAM_FIM) for i, (a, n) in enumerate(ordem)}
    linhas = []
    for a, n in ordem:
        if n not in ps2 or ps2[n] == 0:
            continue
        tam = ps1[n][1] if ps1[n][1] is not None else proximo[n] - a
        tam = min(tam, proximo[n] - a, ps2[n])
        if 0 < tam <= MAX_TAM:
            linhas.append((a & 0x1FFFFF, tam, n))
    with open(saida + ".novo", "w", encoding="utf-8") as f:
        f.write("/* Gerado por ps2/ferramentas/trapacas_mapa.py (ps2_compilar.sh): nao editar.\n")
        f.write("   %d variaveis do jogo com o endereco do PS1 (trapacas GameShark). */\n" % len(linhas))
        # caminho completo: o .c fica na pasta do build, longe do cabeçalho
        h = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "psyz_ps2", "ps2_trapacas_mapa.h"))
        f.write('#include "%s"\n' % h.replace("\\", "/"))
        for _, _, n in linhas:
            f.write("extern unsigned char %s[];\n" % n)
        f.write("const Ps2MapaTrapaca g_Ps2MapaTrapacas[] = {\n")
        for a, t, n in linhas:
            f.write("    {0x%06Xu, 0x%Xu, %s},\n" % (a, t, n))
        if not linhas:
            f.write("    {0u, 0u, 0},\n")
        f.write("};\nconst unsigned g_Ps2MapaTrapacasN = %du;\n" % len(linhas))

    novo = open(saida + ".novo", encoding="utf-8").read()
    velho = open(saida, encoding="utf-8").read() if os.path.exists(saida) else None
    if novo != velho:
        os.replace(saida + ".novo", saida)
        print("trapacas_mapa: %d variaveis (mudou)" % len(linhas))
        sys.exit(10)  # o ps2_compilar.sh religa
    os.remove(saida + ".novo")
    print("trapacas_mapa: %d variaveis" % len(linhas))


if __name__ == "__main__":
    main()
