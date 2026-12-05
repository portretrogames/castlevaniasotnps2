#!/usr/bin/env python3
# Extrai falas XA do SOTN (pela tabela g_XaMusicConfigs do decomp) para WAV — para ouvir a fala
# original ou a da fandub ao traduzir uma cena (o texto tem de combinar com a dublagem).
# Uso: extrai_xa.py <faixa1.bin> <xa_music_config.h> <saida_dir> [patch.ppf] id1 id2 ...
#   id: o número do PLAY_SOUND (ex. 0x358). Com o .ppf, aplica o patch só na memória
#   (nada é gravado no disco do jogo). Só para comparação local: nunca vai para o git.
import os, re, struct, sys, wave

SETOR = 2352
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '.'))
import listar_cd as L


def xa_str1_lba(f):
    pvd = L.ler_setor(f, 16)
    raiz_lba = struct.unpack_from('<I', pvd, 158)[0]
    raiz_tam = struct.unpack_from('<I', pvd, 166)[0]
    saida = []
    L.listar(f, raiz_lba, raiz_tam, '', saida)
    for nome, lba, tam in saida:
        if nome.upper().startswith('SD/XA_STR1'):
            return lba
    raise SystemExit('XA_STR1 não achado')


def configs(h):
    out = []
    for linha in open(h):
        m = re.match(r'\{(0x[0-9A-Fa-f]+|\d+),\s*(0x[0-9A-Fa-f]+|\d+),\s*(0x[0-9A-Fa-f]+|\d+),\s*(\d+),', linha)
        if m:
            out.append(tuple(int(x, 0) for x in m.groups()))
    return out


def ppf_trechos(ppf, ini, fim):
    """Registros do PPF 3.0 que caem em [ini, fim) do .bin: [(off, bytes)]."""
    d = open(ppf, 'rb').read()
    assert d[:5] == b'PPF30', 'só PPF 3.0'
    fim_d = d.find(b'@BEGIN_FILE_ID.DIZ')
    fim_d = len(d) if fim_d < 0 else fim_d
    bloco, undo = d[57], d[58]
    pos = 60 + (1024 if bloco else 0)
    out = []
    while pos < fim_d:
        off = struct.unpack_from('<Q', d, pos)[0]
        n = d[pos + 8]
        if off + n > ini and off < fim:
            out.append((off, d[pos + 9:pos + 9 + n]))
        pos += 9 + n * (2 if undo else 1)
    return out


K0 = (0, 60, 115, 98)
K1 = (0, 0, -52, -55)


def decodifica(setores):
    """Setores Form2 de áudio XA (2352 bytes cada) -> (taxa, canais, amostras int16 intercaladas)."""
    taxa = canais = None
    hist = [[0, 0], [0, 0]]
    amostras = []
    for s in setores:
        coding = s[19]
        st = 2 if (coding & 3) == 1 else 1
        hz = 18900 if (coding >> 2) & 3 == 1 else 37800
        assert (coding >> 4) & 3 == 0, 'XA de 8 bits não tratado'
        taxa, canais = hz, st
        dados = s[24:24 + 2304]
        for g in range(18):
            grupo = dados[g * 128:(g + 1) * 128]
            cabec = grupo[4:12]
            corpo = grupo[16:]
            unidades = []
            for u in range(8):
                p = cabec[u]
                shift, filtro = p & 0x0F, (p >> 4) & 3
                ch = u & 1 if st == 2 else 0
                h = hist[ch]
                saida = []
                for i in range(28):
                    b = corpo[i * 4 + u // 2]
                    n = (b >> ((u & 1) * 4)) & 0xF
                    v = (n << 12) & 0xFFFF
                    if v & 0x8000:
                        v -= 0x10000
                    v >>= shift
                    v += (h[0] * K0[filtro] + h[1] * K1[filtro] + 32) >> 6
                    v = max(-32768, min(32767, v))
                    h[1], h[0] = h[0], v
                    saida.append(v)
                unidades.append(saida)
            if st == 2:
                for u in range(0, 8, 2):
                    for i in range(28):
                        amostras += (unidades[u][i], unidades[u + 1][i])
            else:
                for u in range(8):
                    amostras += unidades[u]
    return taxa, canais, amostras


def main():
    binp, h, saida_dir = sys.argv[1:4]
    resto = sys.argv[4:]
    ppf = resto.pop(0) if resto and resto[0].endswith('.ppf') else None
    os.makedirs(saida_dir, exist_ok=True)
    cfg = configs(h)
    with open(binp, 'rb') as f:
        base = xa_str1_lba(f)
        for ident in resto:
            idx = int(ident, 0) - 0x300
            cd_addr, tam, arq, canal = cfg[idx]
            lba0 = base + cd_addr + canal
            n_setores = tam * 16 + 64  # janela larga: a fala vem intercalada com outros canais
            f.seek(lba0 * SETOR)
            bruto = bytearray(f.read(n_setores * SETOR))
            if ppf:
                ini = lba0 * SETOR
                for off, b in ppf_trechos(ppf, ini, ini + len(bruto)):
                    a = off - ini
                    for k, byte in enumerate(b):
                        if 0 <= a + k < len(bruto):
                            bruto[a + k] = byte
            setores = []
            for k in range(n_setores):
                s = bytes(bruto[k * SETOR:(k + 1) * SETOR])
                fnum, cnum, sub = s[16], s[17], s[18]
                if fnum != arq or cnum != canal or not (sub & 0x04) or not (sub & 0x20):
                    continue
                setores.append(s)
                if sub & 0x80:  # fim do arquivo (EOF) neste canal
                    break
            taxa, canais, amostras = decodifica(setores)
            nome = os.path.join(saida_dir, '%s.wav' % ident)
            with wave.open(nome, 'wb') as w:
                w.setnchannels(canais)
                w.setsampwidth(2)
                w.setframerate(taxa)
                w.writeframes(struct.pack('<%dh' % len(amostras), *amostras))
            print('%s: %d setores, %d Hz, %d canal(is), %.1f s (arquivo %d canal %d) -> %s' %
                  (ident, len(setores), taxa, canais, len(amostras) / canais / taxa, arq, canal, nome))


if __name__ == '__main__':
    main()
