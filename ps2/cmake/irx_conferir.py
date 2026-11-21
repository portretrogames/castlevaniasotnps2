#!/usr/bin/env python3
# Confere um IRX antes de embutir no ELF: o início (vaddr) e a parte com
# conteúdo (FileSiz) de cada segmento LOAD têm que ser múltiplos de 4. O IOP do
# console zera a .bss a partir do fim da .data com escritas de 4 bytes e TRAVA
# ao carregar um módulo desalinhado (o PCSX2 aceita). Achado no port do Tekken
# (kit 0.3.1): tela preta no console com o audsrv do kit 0.3.0.
import struct
import sys

nome = sys.argv[1]
with open(nome, "rb") as f:
    d = f.read()
if len(d) < 52 or d[:6] != b"\x7fELF\x01\x01":
    sys.exit("ERRO: %s não é um ELF de 32 bits little-endian" % nome)
phoff = struct.unpack_from("<I", d, 28)[0]
phentsize, phnum = struct.unpack_from("<HH", d, 42)
if phentsize < 20 or phoff + phnum * phentsize > len(d):
    sys.exit("ERRO: %s com tabela de segmentos inválida" % nome)
ruins, cargas = [], 0
for i in range(phnum):
    tipo, _, vaddr, _, filesz = struct.unpack_from("<5I", d, phoff + i * phentsize)
    if tipo == 1:
        cargas += 1
        if vaddr % 4 or filesz % 4:
            ruins.append("vaddr %s filesz %s" % (hex(vaddr), hex(filesz)))
if not cargas:
    sys.exit("ERRO: %s sem segmento LOAD" % nome)
if ruins:
    sys.exit("ERRO: %s desalinhado (%s): o IOP do console trava ao carregar"
             % (nome, "; ".join(ruins)))
