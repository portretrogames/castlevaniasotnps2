#!/usr/bin/env python3
# Confere um IRX antes de embutir no ELF: a parte com conteúdo de cada
# segmento LOAD (FileSiz) tem que ser múltiplo de 4. O IOP do console zera a
# .bss a partir do fim da .data com escritas de 4 bytes e TRAVA ao carregar um
# módulo com FileSiz desalinhado (o PCSX2 aceita). Achado no port do Tekken
# (kit 0.3.1): tela preta no console com o audsrv do kit 0.3.0.
import struct
import sys

d = open(sys.argv[1], "rb").read()
phoff = struct.unpack_from("<I", d, 28)[0]
phentsize, phnum = struct.unpack_from("<HH", d, 42)
ruins = []
for i in range(phnum):
    tipo, _, _, _, filesz = struct.unpack_from("<5I", d, phoff + i * phentsize)
    if tipo == 1 and filesz % 4:
        ruins.append(hex(filesz))
if ruins:
    sys.exit("ERRO: %s com FileSiz não múltiplo de 4 (%s): o IOP do console trava ao "
             "carregar" % (sys.argv[1], ", ".join(ruins)))
