#!/usr/bin/env python3
# Liga um overlay do SOTN num único .o para entrar no ELF do PS2.
# Chamado pelo CMake (ps2_modulos.cmake):
#   ps2_ligar_overlay.py <gcc> <objcopy> <nome> <saida.o> <objetos...>
#
# Passos:
#  1. gcc -nostdlib -Wl,-r: junta os objetos do overlay;
#  2. objcopy: esconde todos os nomes globais, menos psyz_module_start/stop
#     (renomeados para psyz_mod_<nome>_start/stop): os overlays repetem nomes;
#  3. .data -> .data.mdata_<nome>, .bss -> .bss.mbss_<nome>. Esses nomes caem
#     nas regras *(.data.*) / *(.bss.*) do linkfile do ps2sdk, então ficam
#     DENTRO do .data/.bss do ELF, antes de _end (onde começa o heap do malloc).
#     Com nomes "órfãos" (mbss_x) o ld punha o .bss depois de _end, em cima do
#     heap (achado em 21/11/2026);
#  4. símbolos __ps2mod_<nome>_{dados,bss}_{ini,fim} nas pontas das seções, para
#     o ps2_modulos.c reler o .data do ELF e zerar o .bss ao reabrir o overlay.
import os
import re
import subprocess
import sys


def roda(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(" ".join(cmd) + "\n" + r.stdout + r.stderr)
        sys.exit(r.returncode)
    return r.stdout


def tamanhos(readelf, obj):
    """{nome_da_seção: tamanho} das seções do .o"""
    saida = roda([readelf, "-S", "-W", obj])
    t = {}
    for linha in saida.splitlines():
        m = re.match(r"\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+[0-9a-f]+\s+[0-9a-f]+\s+([0-9a-f]+)", linha)
        if m:
            t[m.group(1)] = int(m.group(2), 16)
    return t


def main():
    gcc, objcopy, nome, saida = sys.argv[1:5]
    objs = sys.argv[5:]
    readelf = re.sub(r"objcopy$", "readelf", objcopy)
    base = os.path.splitext(saida)[0]
    r, loc = base + "_r.o", base + "_loc.o"

    roda([gcc, "-nostdlib", "-Wl,-r", "-o", r] + objs)
    roda([objcopy, "-w",
          "--keep-global-symbol=psyz_module_start",
          "--keep-global-symbol=psyz_module_stop", r, loc])

    t = tamanhos(readelf, loc)
    # o ps2dev.cmake compila com -G0: nada deve ir para .sdata/.sbss (dados
    # endereçados pelo $gp, que este script não renomeia nem reinicia)
    for sec in (".sdata", ".sbss", ".scommon"):
        if t.get(sec):
            sys.exit("%s: overlay com %s (%d bytes): compile com -G0" % (nome, sec, t[sec]))
    ren = base + "_ren.o"
    cmd = [objcopy,
           "--redefine-sym", "psyz_module_start=psyz_mod_%s_start" % nome,
           "--redefine-sym", "psyz_module_stop=psyz_mod_%s_stop" % nome]
    simb = []
    for sec, tipo in ((".data", "dados"), (".bss", "bss")):
        if not t.get(sec):
            continue  # sem .data/.bss (ou vazio): a tabela fica com NULL (símbolo fraco)
        novo = "%s.m%s_%s" % (sec, sec[1:], nome)
        cmd += ["--rename-section", "%s=%s" % (sec, novo)]
        simb += ["--add-symbol", "__ps2mod_%s_%s_ini=%s:0,global" % (nome, tipo, novo)]
        simb += ["--add-symbol", "__ps2mod_%s_%s_fim=%s:%d,global" % (nome, tipo, novo, t[sec])]
    roda(cmd + [loc, ren])                 # 1º renomeia as seções...
    roda([objcopy] + simb + [ren, saida])  # ...depois põe os símbolos nelas

if __name__ == "__main__":
    main()
