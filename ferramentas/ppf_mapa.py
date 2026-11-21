#!/usr/bin/env python3
# Diz quais arquivos do CD um patch PPF (2.0 ou 3.0) muda, sem aplicar nada.
# Uso: python3 ppf_mapa.py "Track 1.bin" patch.ppf [-v]
# Só lê a imagem e o patch; não grava nada.
import os, struct, sys, bisect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

SETOR = 2352

def arquivos_do_cd(bin_):
    import listar_cd as L
    with open(bin_, 'rb') as f:
        pvd = L.ler_setor(f, 16)
        raiz_lba = struct.unpack_from('<I', pvd, 158)[0]
        raiz_tam = struct.unpack_from('<I', pvd, 166)[0]
        saida = []
        L.listar(f, raiz_lba, raiz_tam, '', saida)
    # SD/*.XA etc. são gravados em setores de 2336 dados (Form2): usa o
    # número de setores como ceil(tam/2048), suficiente para mapear.
    return sorted((lba, lba + (tam + 2047) // 2048, nome) for nome, lba, tam in saida)

def registros(ppf):
    d = open(ppf, 'rb').read()
    ver = d[:5]
    fim = d.find(b'@BEGIN_FILE_ID.DIZ')
    fim = len(d) if fim < 0 else fim
    desc = d[6:56].decode('latin-1').strip()
    if ver == b'PPF30':
        bloco, undo = d[57], d[58]
        pos = 60 + (1024 if bloco else 0)
        while pos < fim:
            off = struct.unpack_from('<Q', d, pos)[0]; n = d[pos + 8]
            yield desc, off, n
            pos += 9 + n * (2 if undo else 1)
    elif ver == b'PPF20':
        pos = 1084
        while pos < fim:
            off = struct.unpack_from('<I', d, pos)[0]; n = d[pos + 4]
            yield desc, off, n
            pos += 5 + n
    else:
        raise SystemExit('formato não suportado: %r' % ver)

def main():
    tab = arquivos_do_cd(sys.argv[1])
    inicios = [t[0] for t in tab]
    conta = {}
    total = 0
    desc = ''
    for desc, off, n in registros(sys.argv[2]):
        total += n
        lba = off // SETOR
        i = bisect.bisect_right(inicios, lba) - 1
        nome = tab[i][2] if i >= 0 and lba < tab[i][1] + 600 else '(fora dos arquivos: LBA %d)' % lba
        if i >= 0 and lba >= tab[i][1]:
            nome = '(entre arquivos, depois de %s)' % tab[i][2]
        if lba < 16:
            nome = '(sistema/cabeçalho do CD)'
        c = conta.setdefault(nome, [0, 0])
        c[0] += 1; c[1] += n
    print('patch:', desc)
    print('bytes mudados: %d' % total)
    for nome, (r, b) in sorted(conta.items(), key=lambda x: -x[1][1]):
        print('%10d bytes %7d trechos  %s' % (b, r, nome))

if __name__ == "__main__":
    main()
