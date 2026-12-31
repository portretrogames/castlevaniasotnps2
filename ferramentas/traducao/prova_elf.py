#!/usr/bin/env python3
"""Nenhum gráfico do jogo no ELF em português: procura no ELF os trechos (16 pontos com 4 cores ou mais) das
imagens com texto do disco, que a tradução monta no PS2 a partir do disco do jogador (docs/TRADUCAO.md).

Uso: python3 ferramentas/traducao/prova_elf.py <elf sem compressão>...   (sai 1 se achar algum)
Precisa do disco extraído (referencia/sotn-decomp/disks). No comprimido (sotn.elf do pacote) não acha nada:
passe o sotn_dados.elf."""
import struct
import sys

import imagens as I


def trechos():
    def separa(linha):
        for k in range(0, len(linha) - 3, 4):
            w = [int(q) for q in linha[k:k + 4]]
            if len({c for q in w for c in (q & 15, q >> 4 & 15, q >> 8 & 15, q >> 12)}) >= 4:
                yield struct.pack("<4H", *w)
    alvo = []
    for vr, _nome, x, y, img in I.todas():
        for j in range(len(img)):
            alvo += separa(vr.bloco(x // 4, y + j, len(img[0]) // 4, 1))
    vr = I.Vram().carrega("ST/SEL/F_SEL.BIN")
    for r in range(64):
        alvo += separa(vr.bloco(0x220, 0xB0 + r, 32, 1))
    return alvo


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    alvo = trechos()
    if len(alvo) < 1000:
        raise SystemExit(f"só {len(alvo)} trechos no disco extraído: a prova não vale")
    ruim = 0
    for f in sys.argv[1:]:
        elf = open(f, "rb").read()
        n = sum(t in elf for t in alvo)
        ruim |= n > 0
        print(f"{f}: {n} de {len(alvo)} trechos do disco")
    return ruim


if __name__ == "__main__":
    sys.exit(main())
