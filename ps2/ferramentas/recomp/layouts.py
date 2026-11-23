#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Layouts das structs no PS1 e no PS2, lidos do DWARF de dois .o do mesmo
# arquivo de teste (um compilado como PS1: -mabi=32 sem PLATFORM_PSYZ; outro
# com os flags do build do PS2). O recompilador usa os mapas de bytes para
# que o código original (offsets do PS1) acesse as structs do PS2.
#
# Uso: layouts.py ps1.o ps2.o --diff
import sys
from elftools.elf.elffile import ELFFile


def _nome(die):
    a = die.attributes.get("DW_AT_name")
    return a.value.decode() if a else None


def _tipo(die):
    """segue typedef/const/volatile até o tipo de verdade"""
    while die is not None and die.tag in ("DW_TAG_typedef", "DW_TAG_const_type",
                                          "DW_TAG_volatile_type"):
        if "DW_AT_type" not in die.attributes:
            return None
        die = die.get_DIE_from_attribute("DW_AT_type")
    return die


def _tamanho(die):
    die = _tipo(die)
    if die is None:
        return 0
    if "DW_AT_byte_size" in die.attributes:
        return die.attributes["DW_AT_byte_size"].value
    if die.tag == "DW_TAG_array_type":
        el = die.get_DIE_from_attribute("DW_AT_type")
        n = 1
        for sub in die.iter_children():
            if sub.tag == "DW_TAG_subrange_type":
                if "DW_AT_upper_bound" in sub.attributes:
                    n *= sub.attributes["DW_AT_upper_bound"].value + 1
                elif "DW_AT_count" in sub.attributes:
                    n *= sub.attributes["DW_AT_count"].value
                else:
                    n = 0
        return n * _tamanho(el)
    return 0


def folhas(die, base=0, caminho=""):
    """[(caminho, offset, tamanho, é_ponteiro)] de todos os campos-folha.
    Num union, todos os membros entram (caminhos diferentes, mesmos bytes)."""
    die = _tipo(die)
    if die is None:
        return []
    if die.tag in ("DW_TAG_structure_type", "DW_TAG_union_type"):
        r = []
        for m in die.iter_children():
            if m.tag != "DW_TAG_member":
                continue
            off = 0
            if "DW_AT_data_member_location" in m.attributes:
                off = m.attributes["DW_AT_data_member_location"].value
            nome = _nome(m) or "?"
            t = m.get_DIE_from_attribute("DW_AT_type")
            r += folhas(t, base + off, caminho + "." + nome)
        return r
    if die.tag == "DW_TAG_array_type":
        el = die.get_DIE_from_attribute("DW_AT_type")
        tam_el = _tamanho(el)
        n = _tamanho(die) // tam_el if tam_el else 0
        sub = folhas(el, 0, "")
        if len(sub) == 1 and sub[0][0] == "":
            return [(caminho, base, _tamanho(die), False)]  # vetor de escalares
        r = []
        for i in range(n):
            for c, o, t, p in sub:
                r.append(("%s[%d]%s" % (caminho, i, c), base + i * tam_el + o, t, p))
        return r
    return [(caminho, base, _tamanho(die), die.tag == "DW_TAG_pointer_type")]


def tipos(arquivo):
    """{nome: (folhas, tamanho)} das structs com nome (typedef ou tag)"""
    r = {}
    with open(arquivo, "rb") as f:
        dw = ELFFile(f).get_dwarf_info()
        for cu in dw.iter_CUs():
            for die in cu.iter_DIEs():
                if die.tag not in ("DW_TAG_typedef", "DW_TAG_structure_type",
                                   "DW_TAG_union_type"):
                    continue
                n = _nome(die)
                t = _tipo(die)
                if n and n not in r and t is not None and \
                        t.tag in ("DW_TAG_structure_type", "DW_TAG_union_type") and \
                        "DW_AT_byte_size" in t.attributes:
                    r[n] = (folhas(die), _tamanho(die))
    return r


def mapa(f1, f2, tam1, tam2):
    """mapa de bytes PS1->PS2 (None: byte sem par no PS2) e o inverso"""
    d2 = {}
    for c, o, t, p in f2:
        d2.setdefault(c, (o, t))
    m = [None] * tam1
    inv = [None] * tam2
    for c, o1, t1, p in f1:
        if c not in d2:
            continue
        o2, t2 = d2[c]
        for i in range(min(t1, t2)):  # tamanho mudou: os bytes de baixo
            if o1 + i < tam1 and o2 + i < tam2:
                m[o1 + i] = o2 + i
                inv[o2 + i] = o1 + i
    return m, inv


def main():
    t1, t2 = tipos(sys.argv[1]), tipos(sys.argv[2])
    for n in sorted(set(t1) & set(t2)):
        f1, s1 = t1[n]
        f2, s2 = t2[n]
        l1 = [(c, o, t) for c, o, t, p in f1]
        l2 = [(c, o, t) for c, o, t, p in f2]
        if s1 != s2 or l1 != l2:
            so1 = set(c for c, _, _ in l1)
            so2 = set(c for c, _, _ in l2)
            print("%-28s PS1 0x%-6X PS2 0x%-6X só PS1: %s só PS2: %s" % (
                n, s1, s2, sorted(so1 - so2)[:3], sorted(so2 - so1)[:3]))


if __name__ == "__main__":
    main()
