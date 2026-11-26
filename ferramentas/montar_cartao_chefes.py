#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Monta um cartão de memória do PS1 (.mcr de 128 KB, formato dos emuladores)
# com até 15 saves do SOTN tirados de outros cartões: um em cada bloco, com o
# nome do jogo "BASLUS-00067DRAX" + número do espaço (00..14). É o cartão
# inicial da edição de teste (SOTN_CHEFES.MCR, ps2_cartao.c com TRAPACAS):
# saves de verdade perto de cada chefe.
#
# Uso: python3 ferramentas/montar_cartao_chefes.py <saída.mcr> <cartão.mcr>...
#   (cada cartão de entrada: o 1º save do SOTN dele; na ordem dada)
# Os saves vêm de ../saves_teste (fantasyanime): a saída fica fora do git.
import sys

QUADRO = 128
BLOCO = 8192
TAM = 128 * 1024
PREFIXO = b"BASLUS-00067DRAX"
LIVRE, PRIMEIRO, MEIO, ULTIMO = 0xA0, 0x51, 0x52, 0x53


def xor(q):
    x = 0
    for b in q[:127]:
        x ^= b
    return x


def primeiro_save(img, nome_arq):
    """(quadro do diretório, bloco de dados) do 1º save do SOTN de um bloco."""
    for b in range(1, 16):
        e = img[b * QUADRO:(b + 1) * QUADRO]
        if e[0] != PRIMEIRO or not e[10:10 + len(PREFIXO)] == PREFIXO:
            continue
        tam = int.from_bytes(e[4:8], "little")
        prox = int.from_bytes(e[8:10], "little")
        if tam != BLOCO or prox != 0xFFFF:
            sys.exit(f"{nome_arq}: save de {tam} bytes em vários blocos (não previsto)")
        return bytes(e), img[b * BLOCO:(b + 1) * BLOCO]
    sys.exit(f"{nome_arq}: sem save do SOTN")


def valida(img):
    """As mesmas regras do mc_valida (cartao_ps1.c) + checksum do diretório."""
    if img[0:2] != b"MC" or xor(img[0:QUADRO]) != img[127]:
        return "cabeçalho"
    for b in range(1, 16):
        e = img[b * QUADRO:(b + 1) * QUADRO]
        if xor(e) != e[127]:
            return f"checksum da entrada {b}"
        if e[0] in (MEIO, ULTIMO):
            return f"bloco {b} solto"
    return None


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__ or "uso: montar_cartao_chefes.py <saída> <cartões...>")
    saida, entradas = sys.argv[1], sys.argv[2:]
    if len(entradas) > 15:
        sys.exit("no máximo 15 saves (15 blocos)")
    base = bytearray(open(entradas[0], "rb").read())
    if len(base) != TAM or valida(base):
        sys.exit(f"{entradas[0]}: cartão inválido")
    # diretório e blocos 1..15 zerados como livres (o cabeçalho e a lista de
    # setores ruins, quadros 16..35, ficam os do cartão base)
    for b in range(1, 16):
        e = bytearray(QUADRO)
        e[0] = LIVRE
        e[8:10] = b"\xff\xff"
        e[127] = xor(e)
        base[b * QUADRO:(b + 1) * QUADRO] = e
        base[b * BLOCO:(b + 1) * BLOCO] = bytes(BLOCO)
    for n, arq in enumerate(entradas):
        img = open(arq, "rb").read()
        if len(img) != TAM or valida(img):
            sys.exit(f"{arq}: cartão inválido")
        ent, dados = primeiro_save(img, arq)
        ent = bytearray(ent)
        nome = PREFIXO + b"%02d" % n
        ent[10:10 + 21] = nome + bytes(21 - len(nome))
        ent[127] = xor(ent)
        b = n + 1
        base[b * QUADRO:(b + 1) * QUADRO] = ent
        base[b * BLOCO:(b + 1) * BLOCO] = dados
        print(f"  {nome.decode()}  {arq.split('/')[-1]}")
    erro = valida(base)
    if erro:
        sys.exit(f"cartão montado inválido: {erro}")
    open(saida, "wb").write(base)
    print(f"{saida}: {len(entradas)} saves")


if __name__ == "__main__":
    main()
