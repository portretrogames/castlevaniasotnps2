#!/usr/bin/env python3
# Lista os arquivos do sistema ISO9660 de uma imagem .bin MODE2/2352 do PS1.
# Uso: python3 listar_cd.py "Track 1.bin" [-v]
# Só lê a imagem; não grava nada.
import struct, sys

SETOR = 2352
DADOS = 24  # MODE2 Form1: sync(12) + cabeçalho(4) + subcabeçalho(8)

def ler_setor(f, lba):
    f.seek(lba * SETOR + DADOS)
    return f.read(2048)

def listar(f, lba, tam, caminho, saida):
    lido = 0
    while lido < tam:
        bloco = ler_setor(f, lba + lido // 2048)
        pos = 0
        while pos < 2048:
            n = bloco[pos]
            if n == 0:
                break
            ext_lba = struct.unpack_from('<I', bloco, pos + 2)[0]
            ext_tam = struct.unpack_from('<I', bloco, pos + 10)[0]
            flags = bloco[pos + 25]
            nlen = bloco[pos + 32]
            nome = bloco[pos + 33:pos + 33 + nlen]
            pos += n
            if nome in (b'\x00', b'\x01'):
                continue
            nome = nome.decode('ascii', 'replace').split(';')[0]
            if flags & 2:
                listar(f, ext_lba, ext_tam, caminho + nome + '/', saida)
            else:
                saida.append((caminho + nome, ext_lba, ext_tam))
        lido += 2048

def main():
    with open(sys.argv[1], 'rb') as f:
        pvd = ler_setor(f, 16)
        assert pvd[1:6] == b'CD001', 'não achei o descritor ISO9660'
        raiz_lba = struct.unpack_from('<I', pvd, 156 + 2)[0]
        raiz_tam = struct.unpack_from('<I', pvd, 156 + 10)[0]
        saida = []
        listar(f, raiz_lba, raiz_tam, '', saida)
    pastas = {}
    for nome, lba, tam in saida:
        p = nome.split('/')[0] if '/' in nome else '(raiz)'
        c, t = pastas.get(p, (0, 0))
        pastas[p] = (c + 1, t + tam)
    print('arquivos: %d' % len(saida))
    for p, (c, t) in sorted(pastas.items()):
        print('%-10s %4d arquivos %8.1f MB' % (p, c, t / 1e6))
    if '-v' in sys.argv:
        for nome, lba, tam in saida:
            print('%8d %10d %s' % (lba, tam, nome))

if __name__ == "__main__":
    main()
