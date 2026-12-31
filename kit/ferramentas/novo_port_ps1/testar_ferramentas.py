#!/usr/bin/env python3
"""testar_ferramentas.py — testes do conferir_boot.py e do achar_base.py, sem jogo nenhum (kit 0.57.0)."""
import random
import struct
import sys
from pathlib import Path

AQUI = Path(__file__).resolve().parent
sys.path[:0] = [str(AQUI), str(AQUI.parent.parent / 'ps1/ferramentas')]
from achar_base import bases, veredito  # noqa: E402
from conferir_boot import julgar  # noqa: E402

ruim = 0


def confere(nome, tem, quer):
    global ruim
    if tem != quer:
        ruim += 1
        print('FALHOU: %s: %r, esperado %r' % (nome, tem, quer))


def log(estados, trocas=60, antes='DIAG: EXE ok pc=80010000\n', depois=''):
    return antes + ''.join('DIAG: fps 30.0 (trocas=%d em 2s) seg=%d%s\n' % (trocas, 2 * i, '' if e is None else ' estado=%08x' % e)
                           for i, e in enumerate(estados)) + depois


confere('chegou', julgar(log([0, 1, 1, 3, 3, 3]), estado=[1, 3])[0], 'PASSA')
confere('máscara', julgar(log([0x101, 0x203, 0x303, 0x403, 3]), estado=[1, 3], mascara=0xFF)[0], 'PASSA')
confere('sem estado pedido', julgar(log([None] * 6))[0], 'VIVO')
confere('log sem estado', julgar(log([None] * 6), estado=[3])[0], 'FALHA')
confere('ordem errada', julgar(log([3, 3, 1, 1, 1, 1]), estado=[1, 3])[0], 'FALHA')
confere('não firmou', julgar(log([1, 1, 3, 3, 3, 4]), estado=[1, 3])[0], 'FALHA')
confere('tela parada', julgar(log([3] * 6, trocas=0), estado=[3])[0], 'FALHA')
confere('tela parada aceita', julgar(log([3] * 6, trocas=0), estado=[3], tela_parada=True)[0], 'PASSA')
confere('curto', julgar(log([3, 3]), estado=[3])[0], 'FALHA')
confere('abortou', julgar(log([3] * 6, depois='DIAG: ABORT chamado de 0x1\n'), estado=[3])[0], 'FALHA')
confere('navegador do PS2', julgar('BIOS PS2\nMemory Card\n')[0], 'FALHA')
confere('sem executável', julgar(log([3] * 6, antes='DIAG: x\n'), estado=[3])[0], 'FALHA')
confere('aviso da BIOS', len(julgar(log([3] * 6, depois='BIOS: B0:5B sem tratamento, devolve 0 (ra=1)\n'), estado=[3])[2]), 1)

# um overlay de mentira: 60 funções que se chamam, montado para 80123450
rnd = random.Random(1)
BASE, inicio, w = 0x80123450, [], []
tam = [rnd.randrange(8, 60) for _ in range(60)]
pos = 0
for t in tam:
    inicio.append(pos)
    pos += t
for t in tam:
    f = [0x27BDFFE0] + [0x24420000 | rnd.randrange(0x7FFF) for _ in range(t - 3)] + [0x03E00008, 0x27BD0020]
    f[rnd.randrange(1, t - 3)] = 0x0C000000 | ((BASE + 4 * rnd.choice(inicio)) & 0x0FFFFFFC) >> 2
    w += f
cod = struct.pack('<%dI' % len(w), *w)
r, _ = bases(cod)
confere('base do overlay', (r[0][0], veredito(r)), (BASE, 'certa'))
ruido = struct.pack('<4096I', *[rnd.getrandbits(32) for _ in range(4096)])
confere('ruído não é código', veredito(bases(ruido)[0]) == 'certa', False)

print('testar_ferramentas: %s' % ('%d erro(s)' % ruim if ruim else 'OK'))
sys.exit(1 if ruim else 0)
