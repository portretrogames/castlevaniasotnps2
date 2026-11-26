#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Depois do build: confere o código recompilado de um overlay contra o ELF.
#   - cada símbolo do PS1 que não existe no port com o mesmo nome é resolvido
#     como o runtime faz (rc_apelido: o mais perto abaixo que existe, na tabela
#     do overlay) e tem de cair DENTRO desse símbolo (tamanho do nm -S). Se
#     cai fora (endereço antes do começo de um vetor, por exemplo), o caso vai
#     no apelidos.txt;
#   - toda função C chamada pelo código traduzido tem de ser global.
# Sai com erro se achar problema (o ferramentas/ps2_compilar.sh roda para
# todos os overlays recompilados).
#
# Uso: conferir.py <nm> <ELF final> <overlay>_r.o <rc_overlay.c>
import re
import subprocess
import sys


def nm(prog, arq):
    """{nome: (tipo, tamanho)} dos símbolos globais definidos (as referências
    RCS_* e as chamadas nativas só ligam com global; um static de mesmo nome
    em outro .o não conta)"""
    r = subprocess.run([prog, "-S", arq], capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("conferir: %s %s: %s" % (prog, arq, r.stderr.strip()))
    d = {}
    for linha in r.stdout.splitlines():
        p = linha.split()
        if len(p) == 4:      # endereço tamanho tipo nome
            nome, tipo, tam = p[3], p[2], int(p[1], 16)
        elif len(p) == 3:    # sem tamanho
            nome, tipo, tam = p[2], p[1], 0
        else:
            continue
        if not tipo.isupper() or tipo == "U":
            continue
        if nome not in d or d[nome][1] == 0:
            d[nome] = (tipo, tam)
    return d


def main():
    prog, elf, ovl, rc = sys.argv[1:5]
    simbs = nm(prog, ovl)
    for k, v in nm(prog, elf).items():
        simbs.setdefault(k, v)
    texto = open(rc, encoding="utf-8").read()
    m = re.search(r"static const RcCandidato rc_tabela\[\] = \{(.*?)\};", texto, re.S)
    if not m:
        sys.exit("conferir: %s sem rc_tabela" % rc)
    tabela = [(int(a, 16), k[4:] if k.startswith("RCS_") else k)
              for a, k in re.findall(r"\{(0x[0-9A-F]+)u, (\w+)\}", m.group(1))]
    tabela.sort(reverse=True)
    ruins = 0
    # resoluções por apelido: rc_apelido(...) direto ou RC_RESOLVE(RCS_x, ...)
    # (o recomp.py gera a segunda; as duas passam pela mesma checagem)
    achados = re.findall(r'rc_apelido\("(\w+)", (0x[0-9A-F]+)u', texto)
    achados += re.findall(r'RC_RESOLVE\(RCS_\w+, "(\w+)", (0x[0-9A-F]+)u', texto)
    for nome, end in achados:
        end = int(end, 16)
        if nome in simbs:
            continue  # existe com o nome do PS1
        base = None
        for a, k in tabela:
            if a <= end and end - a < 0x40000 and k in simbs:
                base = (a, k)
                break
        if base is None:
            print("SEM BASE   %-28s 0x%08X" % (nome, end))
            ruins += 1
            continue
        d = end - base[0]
        tam = simbs[base[1]][1]
        if not tam and d:
            # rótulo sem .size (dado em assembly): não dá para saber se cai
            # dentro; conferir no assembly e pôr no apelidos.txt
            print("SEM TAMANHO %-27s = %s + 0x%X" % (nome, base[1], d))
            ruins += 1
        elif tam and d >= tam:
            print("FORA       %-28s = %s + 0x%X (o símbolo tem 0x%X bytes)" % (nome, base[1], d, tam))
            ruins += 1
        elif tam and tam - d <= 0x100 and not nome.startswith(base[1] + "_"):
            # perto do fim da base: pode ser o começo da variável seguinte do
            # PS1 usado como base de vetor (como o D_8007331C = &g_Entities[-1]);
            # conferir no assembly e, se for, pôr no apelidos.txt. Nomes que o
            # splat deriva da base (g_api_PlaySfx, g_pads_1_pressed) são campos.
            print("PERTO FIM  %-28s = %s + 0x%X (o símbolo tem 0x%X bytes)" % (nome, base[1], d, tam))
        else:
            print("           %-28s = %s + 0x%X" % (nome, base[1], d))
    nat = set(re.findall(r"rc_nativa\(\(const void\*\)\(?(?:\(u8\*\))?RCS_(\w+)", texto))
    for n in sorted(nat):
        if n not in simbs:
            print("SEM FUNÇÃO %s (static no .c? ponte em apelidos.txt)" % n)
            ruins += 1
    sys.exit(1 if ruins else 0)


if __name__ == "__main__":
    main()
