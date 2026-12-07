#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Recompilador MIPS (PS1) -> C para o port PS2 do SOTN.
#
# Traduz, instrução por instrução, as funções de um overlay que o sotn-decomp
# ainda deixa em assembly (INCLUDE_ASM nos .c do overlay) a partir do .s que o
# splat extrai do disco (asm/us/...). O C gerado roda com o runtime
# ps2/psyz_ps2/recomp_rt.[ch] (ver o comentário de lá). Também monta, a partir
# dos .s de dados do splat, os dados do overlay que só o assembly define
# (segmentos sem .c no yaml do splat e o INCLUDE_RODATA dos .c).
#
# O código gerado sai do disco do usuário: fica no build, fora do git (como o
# asm/ do sotn-decomp).
#
# Uso: recomp.py <raiz do sotn-decomp> <overlay> <yaml do splat> <saída>
#   overlay: caminho em src/ (st/rno4, boss/bo0...)
# Gera <saída>/rc_<nome>.c, <saída>/dados_<nome>.s e <saída>/fontes.txt (os
# .c do overlay, na ordem do yaml).
import os
import re
import sys

REGS = ["zero", "at", "v0", "v1", "a0", "a1", "a2", "a3",
        "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
        "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7",
        "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra"]
ALIAS_REG = {"s8": "fp", "r0": "zero"}

# globais do jogo que no PS1 são palavras (bool = s32) e no port, bool de 1
# byte: os acessos de 4 bytes viram de 1
ESTREITOS = {"g_PauseAllowed": 1}

RE_INS = re.compile(r"^\s*/\*\s*([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)\s*\*/\s+(\S+)\s*(.*)$")
RE_ROT = re.compile(r"^\s*(\.L\w+):")
RE_SIMB = re.compile(r"^\s*([A-Za-z_]\w*)\s*([+-]\s*(?:0x[0-9A-Fa-f]+|\d+))?\s*$")


class Erro(Exception):
    pass


def num(s):
    """número do assembly; o splat também escreve expressões simples, como
    (0x800000 >> 16) no lui"""
    s = s.replace(" ", "")
    try:
        return int(s, 0)
    except ValueError:
        pass
    if not re.match(r"^[0-9A-Fa-fx()<>&|+\-~*]+$", s):
        raise Erro("número: " + s)
    return int(eval(s, {"__builtins__": {}}, {}))


def reg(s):
    s = s.strip()
    if not s.startswith("$"):
        raise Erro("registrador esperado: " + s)
    r = s[1:]
    r = ALIAS_REG.get(r, r)
    if r not in REGS:
        raise Erro("registrador desconhecido: " + s)
    return r


def rot_ps1(nome):
    """.Lus_801BBE20 -> 0x801BBE20"""
    m = re.search(r"([0-9A-Fa-f]{8})$", nome)
    if not m:
        raise Erro("rótulo sem endereço: " + nome)
    return int(m.group(1), 16)


def rot_c(nome):
    return "L_%08X" % rot_ps1(nome)


def operandos(s):
    """separa por vírgula fora de parênteses (tira o comentário do fim)"""
    s = re.sub(r"/\*.*?\*/", "", s).strip()
    r, prof, cur = [], 0, ""
    for ch in s:
        if ch == "(":
            prof += 1
        elif ch == ")":
            prof -= 1
        if ch == "," and prof == 0:
            r.append(cur.strip())
            cur = ""
        else:
            cur += ch
    if cur.strip():
        r.append(cur.strip())
    return r


class Simbolos:
    """endereços do PS1 dos símbolos (arquivos do splat) e como cada um vira C
    no código gerado"""

    def __init__(self, arquivos):
        self.descartes = set()  # vram de gravações descartadas (conhecidos.txt)
        self.nulos = set()      # vram de acessos por ponteiro nulo do original
        self.aplicados = set()  # os de cima que o tradutor achou
        self.end = {}
        for a in arquivos:
            if not os.path.exists(a):
                continue
            for linha in open(a, encoding="utf-8", errors="ignore"):
                m = re.match(r"\s*([A-Za-z_]\w*)\s*=\s*(0x[0-9A-Fa-f]+)\s*;", linha)
                if m:
                    self.end.setdefault(m.group(1), int(m.group(2), 16))
        self.ordem = sorted((v, k) for k, v in self.end.items())
        self.usados = {}        # nome -> endereço do PS1 (ou None)
        self.apelidos = {}      # nome -> (símbolo do port, deslocamento)
        self.funcs_rc = set()   # funções traduzidas (têm porta com o nome)
        self.nativas = set()    # funções C chamadas por jal

    def endereco(self, nome):
        if nome in self.end:
            return self.end[nome]
        m = re.search(r"_([0-9A-Fa-f]{8})$", nome)
        if m and m.group(1).upper().startswith("80"):
            return int(m.group(1), 16)
        return None

    def expr(self, texto):
        """'sym + 0x10' -> expressão C com o endereço do PS2"""
        m = RE_SIMB.match(texto)
        if not m:
            raise Erro("expressão de símbolo: " + texto)
        nome = m.group(1)
        add = num(m.group(2)) if m.group(2) else 0
        self.usados.setdefault(nome, self.endereco(nome))
        e = "S_%s()" % nome
        if add:
            e = "(%s + 0x%Xu)" % (e, add & 0xFFFFFFFF)
        return e, nome, add

    def candidatos(self, nome, end, n=64, dist=0x40000):
        """símbolos do PS1 logo abaixo de end (o mais perto primeiro). Entre o
        apelido e o símbolo de verdade pode haver muitos outros apelidos (os
        g_Entities_N): a lista é longa, e o nome-base óbvio (g_Entities de
        g_Entities_224, g_api de g_api_PlaySfx) vai na frente."""
        import bisect
        r = []
        partes = nome.split("_")
        for k in range(len(partes) - 1, 0, -1):
            base = "_".join(partes[:k])
            if base in self.end and self.end[base] <= end:
                r.append((self.end[base], base))
                break
        i = bisect.bisect_right(self.ordem, (end, chr(0x10FFFF)))
        while i > 0 and len(r) < n:
            i -= 1
            a, k = self.ordem[i]
            if end - a > dist:
                break
            if k == nome or (a, k) in r:
                continue
            r.append((a, k))
        return r


class Funcao:
    def __init__(self, nome, linhas):
        self.nome = nome
        self.ins = []   # (rótulos, mnem, ops, vram)
        self.palavras = {}  # vram -> palavra da instrução (comandos da GTE)
        rots = []
        for l in linhas:
            m = RE_ROT.match(l)
            if m:
                rots.append(m.group(1))
                continue
            m2 = re.match(r"^\s*jlabel\s+(\.L\w+)", l)
            if m2:
                if m2.group(1) not in rots:
                    rots.append(m2.group(1))
                continue
            m = RE_INS.match(l)
            if m:
                self.ins.append((rots, m.group(4), operandos(m.group(5)), int(m.group(2), 16)))
                # o comentário do splat traz os 4 bytes da instrução (little endian)
                self.palavras[int(m.group(2), 16)] = int.from_bytes(bytes.fromhex(m.group(3)), "little")
                rots = []
        if rots:
            self.ins.append((rots, "nop", [], 0))
        self.rotulos = set()
        for rr, _, _, _ in self.ins:
            self.rotulos.update(rr)


def ler_funcao(caminho, nome):
    linhas = open(caminho, encoding="utf-8").read().split("\n")
    dentro, corpo = False, []
    for l in linhas:
        if re.match(r"^\s*glabel\s+%s\b" % re.escape(nome), l):
            dentro = True
            continue
        if dentro and (re.match(r"^\s*(endlabel|\.size)\s+%s\b" % re.escape(nome), l)):
            break
        if dentro:
            corpo.append(l)
    if not corpo:
        raise Erro("função %s não achada em %s" % (nome, caminho))
    return Funcao(nome, corpo)


DESVIOS = {"beq", "bne", "beqz", "bnez", "bgez", "bgtz", "blez", "bltz",
           "b", "j", "jal", "jr", "jalr", "bal"}


class Tradutor:
    def __init__(self, simb, func):
        self.s = simb
        self.f = func
        self.gte = False
        self.palavra = None
        self.cenas = self.achar_cenas()

    def achar_cenas(self):
        """vram dos addu que montam um endereço de roteiro de cena: a palavra
        do roteiro em nibbles (script_word: x = (x << 4) | b, pelo menos 3
        vezes) mais 'lui r, 0x10'. É o CS_PTR do C (CutsceneAddrToPc(x +
        0x100000)): o valor é endereço do PS1 sem os 4 bits de cima, que no
        PS2 cairia na RAM do próprio programa; o C gerado traduz com rc_cena().
        Só dentro do mesmo bloco (para em rótulo, desvio e chamada) e seguindo
        quem escreveu por último cada registrador."""
        ins = self.f.ins
        achados = set()

        NAO_ESCREVE = {"sw", "sh", "sb", "swl", "swr", "swc2", "mtc2", "ctc2",
                       "mthi", "mtlo", "mtc0", "ctc0", "mult", "multu", "div",
                       "divu", "nop", "break", "sync"}

        def escreve(k):
            """registrador que a instrução k escreve (None se nenhum)"""
            _, mn, ops, _ = ins[k]
            if not ops or mn in DESVIOS or mn in NAO_ESCREVE:
                return None
            # só registradores com nome ($t0...): os números são da GTE
            return reg(ops[0]) if re.match(r"^\$[a-z]", ops[0]) else None

        def ultimo_escritor(r, k):
            """índice da última instrução antes de k, no mesmo bloco, que
            escreve r; None se não há (o bloco começa num rótulo: outro
            caminho pode chegar ali com outro valor; chamadas mudam tudo)"""
            while k > 0:
                if ins[k][0]:
                    return None  # k tem rótulo: o bloco começa em k
                k -= 1
                if ins[k][1] in ("jal", "jalr"):
                    return None
                if escreve(k) == r:
                    return k
            return None

        def imediato(t):
            return not t.startswith("%")

        def de_lbu(r, k):
            """r, lido na instrução k, veio de um lbu (byte do roteiro)"""
            e = ultimo_escritor(r, k)
            return e is not None and ins[e][1] == "lbu"

        for i, (_, mn, ops, vram) in enumerate(ins):
            if mn != "addu" or len(ops) != 3:
                continue
            a, b = reg(ops[1]), reg(ops[2])
            if a == b:
                continue
            for lui, outro in ((a, b), (b, a)):
                k = ultimo_escritor(lui, i)
                if k is None:
                    continue
                _, mk, ok, _ = ins[k]
                if mk != "lui" or len(ok) != 2 or not imediato(ok[1]) or num(ok[1]) != 0x10:
                    continue
                # quem escreveu 'outro', de trás para frente: or com um byte
                # do roteiro, sll x,x,4, or, sll... (x = (x << 4) | byte)
                pares = 0
                quer = "or"
                k = ultimo_escritor(outro, i)
                while k is not None:
                    _, mk, ok, _ = ins[k]
                    if quer == "or":
                        if mk != "or" or len(ok) != 3:
                            break
                        o1, o2 = reg(ok[1]), reg(ok[2])
                        if outro not in (o1, o2):
                            break
                        byte = o2 if o1 == outro else o1
                        if not de_lbu(byte, k):
                            break
                        quer = "sll"
                    else:
                        if mk != "sll" or len(ok) != 3 or reg(ok[1]) != outro or \
                                not imediato(ok[2]) or num(ok[2]) != 4:
                            break
                        pares += 1
                        quer = "or"
                    k = ultimo_escritor(outro, k)
                if pares >= 3:
                    achados.add(vram)
                    break
        return achados

    def R(self, s):
        r = reg(s)
        return "0u" if r == "zero" else r

    def W(self, s):
        r = reg(s)
        return None if r == "zero" else r

    def imm(self, s):
        """imediato ou %lo(sym) -> expressão C (u32, com sinal estendido)"""
        s = s.strip()
        m = re.match(r"^%lo\((.*)\)$", s)
        if m:
            e, _, _ = self.s.expr(m.group(1))
            return "RC_LO(%s)" % e
        m = re.match(r"^%hi\((.*)\)$", s)
        if m:
            raise Erro("%hi fora do lui: " + s)
        return "0x%Xu" % (num(s) & 0xFFFFFFFF)

    def immu(self, s):
        """imediato sem sinal (andi/ori/xori)"""
        s = s.strip()
        if s.startswith("%"):
            raise Erro("%%lo em instrução lógica: " + s)
        return "0x%Xu" % (num(s) & 0xFFFF)

    def mem(self, s):
        """off($reg) -> (endereço C, nome do símbolo se for %lo(sym))"""
        m = re.match(r"^(.*)\((\$\w+)\)$", s.strip())
        if not m:
            raise Erro("operando de memória: " + s)
        off, base = m.group(1).strip(), self.R(m.group(2))
        nome = None
        if off.startswith("%lo("):
            e, nome, _ = self.s.expr(off[4:-1])
            o = "RC_LO(%s)" % e
        elif off == "":
            o = "0u"
        else:
            o = "0x%Xu" % (num(off) & 0xFFFFFFFF)
        if base == "0u":
            return o, nome
        if o == "0u" or o == "0x0u":
            return base, nome
        return "%s + %s" % (base, o), nome

    def simples(self, mn, ops):
        """instrução sem desvio -> lista de linhas C"""
        if mn == "nop" or mn == "break" or mn == "sync":
            return []
        if mn in ("lw", "lh", "lhu", "lb", "lbu"):
            d = self.W(ops[0])
            a, nome = self.mem(ops[1])
            if nome in ESTREITOS and mn == "lw":
                mn = "lbu"
            m = {"lw": "RC_LW", "lh": "RC_LH", "lhu": "RC_LHU", "lb": "RC_LB", "lbu": "RC_LBU"}[mn]
            if self.vram in self.s.nulos:
                m += "_NULO"  # conhecidos.txt: ponteiro nulo do original, sem aviso
                self.s.aplicados.add(self.vram)
            if d is None:
                return ["(void)%s(%s);" % (m, a)]
            return ["%s = %s(%s);" % (d, m, a)]
        if mn in ("sw", "sh", "sb") and self.vram in self.s.descartes:
            self.s.aplicados.add(self.vram)
            return ["(void)0; /* conhecidos.txt: gravação descartada (bug do original) */"]
        if mn in ("sw", "sh", "sb"):
            v = self.R(ops[0])
            a, nome = self.mem(ops[1])
            if nome in ESTREITOS and mn == "sw":
                mn = "sb"
            m = {"sw": "RC_SW", "sh": "RC_SH", "sb": "RC_SB"}[mn]
            if self.vram in self.s.nulos:
                m += "_NULO"  # conhecidos.txt: ponteiro nulo do original, sem aviso
                self.s.aplicados.add(self.vram)
            return ["%s(%s, %s);" % (m, a, v)]
        if mn in ("lwl", "lwr"):
            d = self.W(ops[0])
            a, _ = self.mem(ops[1])
            if d is None:
                return []
            return ["%s = RC_%s(%s, %s);" % (d, mn.upper(), a, d)]
        if mn in ("swl", "swr"):
            v = self.R(ops[0])
            a, _ = self.mem(ops[1])
            return ["RC_%s(%s, %s);" % (mn.upper(), a, v)]
        if mn == "lui":
            d = self.W(ops[0])
            if d is None:
                return []
            m = re.match(r"^%hi\((.*)\)$", ops[1])
            if m:
                e, _, _ = self.s.expr(m.group(1))
                return ["%s = RC_HI(%s);" % (d, e)]
            return ["%s = 0x%Xu;" % (d, (num(ops[1]) & 0xFFFF) << 16)]
        if mn in ("addiu", "addi"):
            d = self.W(ops[0])
            if d is None:
                return []
            return ["%s = %s + %s;" % (d, self.R(ops[1]), self.imm(ops[2]))]
        if mn in ("addu", "add", "subu", "sub", "and", "or", "xor", "nor", "slt", "sltu",
                  "sllv", "srlv", "srav"):
            if len(ops) == 2:
                ops = [ops[0]] + ops
            d = self.W(ops[0])
            if d is None:
                return []
            a, b = self.R(ops[1]), self.R(ops[2])
            if mn == "addu" and self.vram in self.cenas:
                return ["%s = rc_cena(%s + %s);" % (d, a, b)]
            e = {"addu": "%s + %s", "add": "%s + %s", "subu": "%s - %s", "sub": "%s - %s",
                 "and": "%s & %s", "or": "%s | %s", "xor": "%s ^ %s", "nor": "~(%s | %s)",
                 "slt": "(u32)((s32)%s < (s32)%s)", "sltu": "(u32)(%s < %s)",
                 "sllv": "%s << (%s & 31)", "srlv": "%s >> (%s & 31)",
                 "srav": "(u32)((s32)%s >> (%s & 31))"}[mn] % (a, b)
            return ["%s = %s;" % (d, e)]
        if mn in ("andi", "ori", "xori"):
            d = self.W(ops[0])
            if d is None:
                return []
            op = {"andi": "&", "ori": "|", "xori": "^"}[mn]
            return ["%s = %s %s %s;" % (d, self.R(ops[1]), op, self.immu(ops[2]))]
        if mn in ("slti", "sltiu"):
            d = self.W(ops[0])
            if d is None:
                return []
            i = self.imm(ops[2])
            if mn == "slti":
                return ["%s = (u32)((s32)%s < (s32)%s);" % (d, self.R(ops[1]), i)]
            return ["%s = (u32)(%s < %s);" % (d, self.R(ops[1]), i)]
        if mn in ("sll", "srl", "sra"):
            d = self.W(ops[0])
            if d is None:
                return []
            sa = num(ops[2]) & 31
            a = self.R(ops[1])
            if mn == "sll":
                return ["%s = %s << %d;" % (d, a, sa)]
            if mn == "srl":
                return ["%s = %s >> %d;" % (d, a, sa)]
            return ["%s = (u32)((s32)%s >> %d);" % (d, a, sa)]
        if mn in ("negu", "neg"):
            d = self.W(ops[0])
            return [] if d is None else ["%s = 0u - %s;" % (d, self.R(ops[1]))]
        if mn == "move":
            d = self.W(ops[0])
            return [] if d is None else ["%s = %s;" % (d, self.R(ops[1]))]
        if mn == "not":
            d = self.W(ops[0])
            return [] if d is None else ["%s = ~%s;" % (d, self.R(ops[1]))]
        if mn == "li":
            d = self.W(ops[0])
            return [] if d is None else ["%s = 0x%Xu;" % (d, num(ops[1]) & 0xFFFFFFFF)]
        if mn in ("mult", "multu", "div", "divu"):
            if len(ops) == 3:  # div $zero, $a, $b
                ops = ops[1:]
            a, b = self.R(ops[0]), self.R(ops[1])
            if mn == "mult":
                return ["{ s64 p_ = (s64)(s32)%s * (s32)%s; lo = (u32)p_; hi = (u32)(p_ >> 32); }" % (a, b)]
            if mn == "multu":
                return ["{ u64 p_ = (u64)%s * %s; lo = (u32)p_; hi = (u32)(p_ >> 32); }" % (a, b)]
            if mn == "div":
                return ["rc_div((s32)%s, (s32)%s, &lo, &hi);" % (a, b)]
            return ["rc_divu(%s, %s, &lo, &hi);" % (a, b)]
        if mn in ("mfhi", "mflo"):
            d = self.W(ops[0])
            return [] if d is None else ["%s = %s;" % (d, mn[2:])]
        if mn in ("mthi", "mtlo"):
            return ["%s = %s;" % (mn[2:], self.R(ops[0]))]
        if mn in ("lwc2", "swc2", "mtc2", "mfc2", "ctc2", "cfc2") or mn.isupper():
            return self.gte_ins(mn, ops)
        raise Erro("instrução não suportada: %s %s" % (mn, ", ".join(ops)))

    def gte_ins(self, mn, ops):
        """GTE (COP2): pela emulação do runtime (recomp_gte.c)"""
        self.gte = True
        if mn == "lwc2":
            a, _ = self.mem(ops[1])
            return ["rc_gte_dados(%d, RC_LW(%s));" % (self.cop2(ops[0]), a)]
        if mn == "swc2":
            a, _ = self.mem(ops[1])
            return ["RC_SW(%s, rc_gte_le_dados(%d));" % (a, self.cop2(ops[0]))]
        if mn == "mtc2":
            return ["rc_gte_dados(%d, %s);" % (self.cop2(ops[1]), self.R(ops[0]))]
        if mn == "ctc2":
            return ["rc_gte_ctrl(%d, %s);" % (self.cop2(ops[1]), self.R(ops[0]))]
        if mn in ("mfc2", "cfc2"):
            d = self.W(ops[0])
            f = "rc_gte_le_dados" if mn == "mfc2" else "rc_gte_le_ctrl"
            return [] if d is None else ["%s = %s(%d);" % (d, f, self.cop2(ops[1]))]
        # comando (RTPS, MVMVA 1, 2, 3, 3, 0...): a palavra da instrução é
        # 0x4A000000 | comando; o PsyZ decodifica os campos (sf, mx, v, cv, lm)
        w = self.palavra
        if w is None or (w >> 25) != 0x25:
            raise Erro("comando da GTE sem a palavra da instrução: %s" % mn)
        return ["rc_gte_cmd(0x%07Xu);" % (w & 0x1FFFFFF)]

    def cop2(self, s):
        s = s.strip().lstrip("$")
        m = re.match(r"^(\d+)$", s)
        if m:
            return int(m.group(1))
        nomes = ["vxy0", "vz0", "vxy1", "vz1", "vxy2", "vz2", "rgb", "otz",
                 "ir0", "ir1", "ir2", "ir3", "sxy0", "sxy1", "sxy2", "sxyp",
                 "sz0", "sz1", "sz2", "sz3", "rgb0", "rgb1", "rgb2", "res1",
                 "mac0", "mac1", "mac2", "mac3", "irgb", "orgb", "lzcs", "lzcr"]
        if s in nomes:
            return nomes.index(s)
        m = re.match(r"^(?:cop2r|c2_?)?(\d+)$", s)
        if m:
            return int(m.group(1))
        raise Erro("registrador da GTE: " + s)

    def condicao(self, mn, ops):
        if mn == "beq":
            return "%s == %s" % (self.R(ops[0]), self.R(ops[1])), ops[2]
        if mn == "bne":
            return "%s != %s" % (self.R(ops[0]), self.R(ops[1])), ops[2]
        if mn == "beqz":
            return "%s == 0u" % self.R(ops[0]), ops[1]
        if mn == "bnez":
            return "%s != 0u" % self.R(ops[0]), ops[1]
        if mn == "bgez":
            return "(s32)%s >= 0" % self.R(ops[0]), ops[1]
        if mn == "bgtz":
            return "(s32)%s > 0" % self.R(ops[0]), ops[1]
        if mn == "blez":
            return "(s32)%s <= 0" % self.R(ops[0]), ops[1]
        if mn == "bltz":
            return "(s32)%s < 0" % self.R(ops[0]), ops[1]
        raise Erro("desvio: " + mn)

    def chamada(self, alvo_c, nativa):
        if not nativa:
            return ["rc.a0 = a0; rc.a1 = a1; rc.a2 = a2; rc.a3 = a3; rc.sp = sp;",
                    "%s();" % alvo_c,
                    "v0 = rc.v0; v1 = rc.v1;"]
        return ["v0 = rc_nativa((const void*)%s, a0, a1, a2, a3, sp);" % alvo_c]


    def traduzir(self):
        f = self.f
        out = []
        ins = f.ins
        i = 0
        while i < len(ins):
            rots, mn, ops, vram = ins[i]
            for r in rots:
                out.append("%s:;" % rot_c(r))
            if mn in DESVIOS:
                if i + 1 >= len(ins):
                    raise Erro("%s: desvio sem delay slot no fim" % f.nome)
                rots_d, mn_d, ops_d, _ = ins[i + 1]
                if mn_d in DESVIOS:
                    raise Erro("%s: desvio no delay slot" % f.nome)
                self.palavra = f.palavras.get(ins[i + 1][3])
                self.vram = ins[i + 1][3]
                atraso = self.simples(mn_d, ops_d)
                self.vram = vram
                bloco = self.desvio(mn, ops, atraso)
                out.append("{ " + " ".join(bloco) + " }")
                if rots_d:
                    # rótulo no delay slot: quem salta para lá só executa ele
                    pula = "D_%08X" % vram
                    out.append("goto %s;" % pula)
                    for r in rots_d:
                        out.append("%s:;" % rot_c(r))
                    out += atraso
                    out.append("%s:;" % pula)
                i += 2
                continue
            self.palavra = f.palavras.get(vram)
            self.vram = vram
            out += self.simples(mn, ops)
            i += 1
        return out

    def desvio(self, mn, ops, atraso):
        if mn in ("b",):
            return atraso + ["goto %s;" % rot_c(ops[0])]
        if mn == "j":
            alvo = ops[0]
            if alvo.startswith(".L"):
                return atraso + ["goto %s;" % rot_c(alvo)]
            # j para outra função (tail call)
            return atraso + self.ligacao(alvo) + ["RC_RET;"]
        if mn in ("jal", "bal"):
            return atraso + self.ligacao(ops[0])
        if mn == "jr":
            r = reg(ops[0])
            if r == "ra":
                return atraso + ["RC_RET;"]
            alvos = sorted(set(rot_ps1(x) for x in self.f.rotulos))
            casos = " ".join("case 0x%08Xu: goto L_%08X;" % (a, a) for a in alvos)
            return ["u32 t_ = %s;" % r] + atraso + [
                "switch (t_) { %s default: rc_salto_invalido(\"%s\", t_); RC_RET; }" % (casos, self.f.nome)]
        if mn == "jalr":
            # ponteiro de função lido da memória: se for inválido, o runtime
            # diz de onde veio (função e endereço do PS1 do jalr)
            r = reg(ops[-1])
            return ["u32 t_ = %s;" % r] + atraso + [
                "v0 = rc_nativa_ind(t_, a0, a1, a2, a3, sp, \"%s\", 0x%08Xu);" % (self.f.nome, self.vram)]
        cond, alvo = self.condicao(mn, ops)
        return ["int c_ = %s;" % cond] + atraso + ["if (c_) goto %s;" % rot_c(alvo)]

    def ligacao(self, alvo):
        if alvo in self.s.funcs_rc:
            return self.chamada("rc_" + alvo, False)
        if alvo in self.s.apelidos:  # função static em C: ponte (apelidos.txt)
            base, off = self.s.apelidos[alvo]
            self.s.nativas.add(base)
            return self.chamada("((u8*)RCS_%s + %d)" % (base, off), True)
        self.s.nativas.add(alvo)
        return self.chamada("RCS_" + alvo, True)


def ler_yaml_segmentos(yaml):
    """[(offset, tipo, nome)] dos subsegmentos do yaml do splat"""
    r = []
    for l in open(yaml, encoding="utf-8"):
        m = re.match(r"^\s*-\s*\[\s*(0x[0-9A-Fa-f]+)\s*(?:,\s*([\w.]+)\s*(?:,\s*([\w/]+))?)?\s*\]", l)
        if m:
            r.append((int(m.group(1), 16), m.group(2), m.group(3)))
    return r


def converter_dados(texto):
    """.s de dados do splat -> GAS do EE (rótulos .L dos jtbl viram números)"""
    out = []
    for l in texto.split("\n"):
        s = re.sub(r"/\*.*?\*/", "", l).strip()
        if not s or s.startswith(".include") or s.startswith(".set"):
            continue
        if s.startswith(".section"):
            # alinhamento do PS1 (8 cobre tudo) dentro da seção certa
            out.append("    " + s)
            out.append("    .balign 8")
            continue
        m = re.match(r"^(glabel|dlabel|jlabel)\s+(\S+)", s)
        if m:
            out.append(".globl %s\n%s:" % (m.group(2), m.group(2)))
            continue
        if re.match(r"^(enddlabel|endlabel|nonmatching)\b", s):
            continue
        s = re.sub(r"\.word\s+(\.L\w+)", lambda m: ".word 0x%08X" % rot_ps1(m.group(1)), s)
        out.append("    " + s)
    return "\n".join(out)


def asm_ativos(cc, raiz, ovl, c):
    """INCLUDE_ASM/INCLUDE_RODATA que valem no build do PS2 (o pré-processador
    do próprio compilador, com as definições do build: os que estão dentro de
    #if TARGET == TARGET_PSP e afins somem)"""
    import subprocess
    t = open(c, encoding="utf-8").read()
    t = re.sub(r"\bINCLUDE_ASM\s*\(", "RC_MARCA_ASM(", t)
    t = re.sub(r"\bINCLUDE_RODATA\s*\(", "RC_MARCA_RODATA(", t)
    nome = os.path.basename(ovl)
    inc = ["include", "src/dra", "src/pc", "src/st/" + nome, "src/boss/" + nome,
           "tools/psyz/psyz/include"]
    cmd = [cc, "-E", "-P", "-x", "c", "-", "-I" + os.path.dirname(c)]
    cmd += ["-I" + os.path.join(raiz, i) for i in inc]
    cmd += ["-D" + d for d in ("_USE_MATH_DEFINES", "PLATFORM_PSYZ", "PERMUTER", "NON_MATCHING",
                               "HARD_LINK", "_internal_version_us", "__psyz", "OVERLAY_BUILD",
                               "_EE", "PS2", "__PS2__")]
    cmd += ["-DRC_MARCA_ASM(p,n)=__rc_asm__ p n", "-DRC_MARCA_RODATA(p,n)=__rc_rodata__ p n"]
    r = subprocess.run(cmd, input=t, capture_output=True, text=True)
    if r.returncode != 0:
        raise Erro("pré-processador em %s: %s" % (c, r.stderr[-2000:]))
    fs = re.findall(r'__rc_asm__\s*"([^"]+)"\s*(\w+)', r.stdout)
    rs = re.findall(r'__rc_rodata__\s*"([^"]+)"\s*(\w+)', r.stdout)
    return fs, rs


def gravar(arq, texto):
    """só regrava se mudou: o CMake roda o recomp.py a cada reconfiguração
    e um arquivo regravado igual faria o ninja recompilar o overlay"""
    try:
        if open(arq, encoding="utf-8").read() == texto:
            return
    except FileNotFoundError:
        pass
    open(arq, "w", encoding="utf-8").write(texto)


def main():
    raiz, ovl, yaml, saida = sys.argv[1:5]
    cc = sys.argv[5] if len(sys.argv) > 5 else "mips64r5900el-ps2-elf-gcc"
    nome = os.path.basename(ovl)
    src = os.path.join(raiz, "src", ovl)
    asmd = os.path.join(raiz, "asm", "us", ovl)
    os.makedirs(saida, exist_ok=True)

    # símbolos: os do yaml (symbol_addrs_path) e os automáticos do splat
    arqs = []
    txt = open(yaml, encoding="utf-8").read()
    m = re.search(r"symbol_addrs_path:\s*\n((?:\s*-\s*\S+\s*\n)+)", txt)
    if m:
        arqs += [os.path.join(raiz, x) for x in re.findall(r"-\s*(\S+)", m.group(1))]
    arqs += [os.path.join(raiz, x) for x in re.findall(r"undefined_(?:funcs|syms)_auto_path:\s*(\S+)", txt)]
    simb = Simbolos(arqs)
    # apelidos (apelidos.txt): símbolo do PS1 = símbolo do port + deslocamento
    # (a linha do overlay vale mais que a de '*', em qualquer ordem no arquivo)
    apelidos, gerais = {}, {}
    for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "apelidos.txt"), encoding="utf-8"):
        l = l.split("#")[0].split()
        if len(l) >= 6 and l[0] in (nome, "*") and l[2] == "=" and l[4] == "+":
            (apelidos if l[0] == nome else gerais)[l[1]] = (l[3], num(l[5]))
    for k, v in gerais.items():
        apelidos.setdefault(k, v)
    simb.apelidos = apelidos
    # bugs do original que o recompilado não repete (conhecidos.txt)
    arq_conhecidos = os.path.join(os.path.dirname(os.path.abspath(__file__)), "conhecidos.txt")
    simb.descartes = set()
    simb.nulos = set()
    with open(arq_conhecidos, encoding="utf-8") as f:
        for k, l in enumerate(f):
            l = l.split("#")[0].split()
            if not l:
                continue
            try:
                if len(l) != 3 or l[2] not in ("descarta", "nulo"):
                    raise ValueError
                end = int(l[1], 16)
            except ValueError:
                raise Erro("conhecidos.txt:%d: esperado 'overlay endereço(hex) descarta|nulo'" % (k + 1))
            if l[0] == nome:
                if end in simb.descartes or end in simb.nulos:
                    raise Erro("conhecidos.txt:%d: 0x%08X já tem uma ação" % (k + 1, end))
                (simb.descartes if l[2] == "descarta" else simb.nulos).add(end)

    # .c do overlay (ordem do yaml) e as funções/rodata ainda em assembly
    segs = ler_yaml_segmentos(yaml)
    fontes = []
    for off, tipo, n in segs:
        if n and tipo and tipo.lstrip(".") in ("data", "rodata", "bss", "c", "sbss", "sdata") \
                and (tipo.startswith(".") or tipo == "c"):
            c = os.path.join(src, n + ".c")
            if os.path.exists(c) and c not in fontes:
                fontes.append(c)
    # (os gen/*.c fora do yaml, como gen/rooms.c, são do port do PC: no
    # yaml do splat esses dados estão nos segmentos em assembly)
    asm_funcs, asm_rodata = [], []
    for c in fontes:
        t = open(c, encoding="utf-8").read()
        if "INCLUDE_ASM" not in t and "INCLUDE_RODATA" not in t:
            continue
        fs, rs = asm_ativos(cc, raiz, ovl, c)
        asm_funcs += fs
        asm_rodata += rs

    funcoes = []
    outras = 0
    if asm_funcs and not os.path.isdir(os.path.join(asmd, "nonmatchings")):
        raise Erro("sem %s/nonmatchings: rode o splat do overlay" % asmd)
    us = []
    for pasta, f in asm_funcs:
        s = os.path.join(asmd, "nonmatchings", pasta.split("nonmatchings/")[-1], f + ".s")
        if not os.path.exists(s):
            # o pré-processador já tirou os INCLUDE_ASM de outras versões:
            # faltar o .s é extração incompleta (rode o splat de novo)
            raise Erro("falta %s (extração do splat incompleta? apague o "
                       "%s e compile de novo)" % (s, os.path.join(asmd, ".splat_ps2")))
        us.append((pasta, f))
        funcoes.append(ler_funcao(s, f))
    asm_funcs = us
    simb.funcs_rc = set(f.nome for f in funcoes)

    corpos = []
    gte = False
    ncenas = 0
    for f in funcoes:
        t = Tradutor(simb, f)
        linhas = t.traduzir()
        gte |= t.gte
        ncenas += len(t.cenas)
        corpos.append((f, linhas))
    sobra = (simb.descartes | simb.nulos) - simb.aplicados
    if sobra:
        # endereço errado, instrução que não é load/store, ou a função já
        # virou C no sotn-decomp: a entrada do conhecidos.txt não vale mais
        raise Erro("conhecidos.txt: %s sem instrução de memória correspondente em %s"
                   % (", ".join("0x%08X" % x for x in sorted(sobra)), nome))

    # --- C gerado ---
    o = []
    o.append("// Gerado por ps2/ferramentas/recomp/recomp.py a partir do assembly do")
    o.append("// overlay %s (asm/us/%s). Não editar." % (nome, ovl))
    rt = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "psyz_ps2")
    o.append('#include "%s"' % os.path.normpath(os.path.join(rt, "recomp_rt.h")))
    if gte:
        o.append('#include "%s"' % os.path.normpath(os.path.join(rt, "recomp_gte.h")))
    o.append("#pragma GCC diagnostic ignored \"-Wunused-variable\"")
    o.append("#pragma GCC diagnostic ignored \"-Wunused-but-set-variable\"")
    o.append("#pragma GCC diagnostic ignored \"-Wunused-label\"")
    # os símbolos são declarados char[] sem tamanho: o gcc acha que escrever
    # neles estoura (o tamanho de verdade está no .c ou no .s de dados)
    o.append("#pragma GCC diagnostic ignored \"-Wstringop-overflow\"")
    o.append("#pragma GCC diagnostic ignored \"-Warray-bounds\"")
    o.append("#define RC_RET { rc.v0 = v0; rc.v1 = v1; return; }")
    # Acessos à memória em funções (uma chamada no lugar da checagem de faixa
    # do RC_P repetida em cada acesso): mesma conta, o código fica bem menor.
    # Os RC_* do recomp_rt.h seguem os mesmos para quem não é código gerado.
    for q, suf in (("RC_P", ""), ("RC_PQ", "_NULO")):
        for n, t, tam, ext in (("LW", "u32", 4, "u32"), ("LH", "s16", 2, "(u32)(s32)"),
                               ("LHU", "u16", 2, "(u32)"), ("LB", "s8", 1, "(u32)(s32)"),
                               ("LBU", "u8", 1, "(u32)")):
            o.append("static __attribute__((noinline, unused)) u32 RCF_%s%s(u32 a) { return %s*(%s*)%s(a, %d); }" % (
                n, suf, "" if n == "LW" else ext + " ", t, q, tam))
        for n, t, tam in (("SW", "u32", 4), ("SH", "u16", 2), ("SB", "u8", 1)):
            o.append("static __attribute__((noinline, unused)) void RCF_%s%s(u32 a, u32 v) { *(%s*)%s(a, %d) = (%s)v; }" % (
                n, suf, t, q, tam, t))
        for n in ("LW", "LH", "LHU", "LB", "LBU"):
            o.append("#undef RC_%s%s\n#define RC_%s%s(a) RCF_%s%s(a)" % (n, suf, n, suf, n, suf))
        for n in ("SW", "SH", "SB"):
            o.append("#undef RC_%s%s\n#define RC_%s%s(a, v) RCF_%s%s((a), (v))" % (n, suf, n, suf, n, suf))
    o.append("")
    # Símbolos. Fortes (erro de link se faltarem): funções chamadas por jal,
    # bases do apelidos.txt e nomes sem endereço do PS1. Fracos: os outros
    # usados e os da tabela de candidatos (os que não existem no port ficam
    # NULL e viram apelido: rc_apelido).
    fortes = set(n for n in simb.nativas if n not in simb.funcs_rc)
    fracos = set()
    # (endereço do PS1, nome): vários nomes no mesmo endereço ficam todos (o
    # primeiro pode não existir no port; o rc_apelido segue para o próximo)
    tabela = set()
    acessos = []
    for n in sorted(simb.usados):
        end = simb.usados[n]
        if n in simb.funcs_rc:
            acessos.append("static inline u32 S_%s(void) { return RC_END(%s); }" % (n, n))
            continue
        if n in simb.apelidos:
            base, off = simb.apelidos[n]
            if base not in simb.funcs_rc:
                fortes.add(base)
            b = base if base in simb.funcs_rc else "RCS_" + base
            acessos.append("static inline u32 S_%s(void) { return RC_END(%s) + 0x%Xu; }" % (n, b, off & 0xFFFFFFFF))
            continue
        if end is None:
            fortes.add(n)
            acessos.append("static inline u32 S_%s(void) { return RC_END(RCS_%s); }" % (n, n))
            continue
        if 0x1F800000 <= end < 0x1F800400:
            # scratchpad: fica o endereço do PS1 (o RC_P leva ao g_Scratchpad)
            acessos.append("static inline u32 S_%s(void) { return 0x%08Xu; }" % (n, end))
            continue
        fracos.add(n)
        for a, k in simb.candidatos(n, end):
            tabela.add((a, k))
        # S_xxx fora de linha (uma chamada por uso, em vez de repetir a
        # checagem e a resolução em cada uso); a resolução roda até achar o
        # símbolo, como antes
        acessos.append(
            "static __attribute__((noinline, unused)) u32 S_%s(void) {\n"
            "    static u32 e;\n"
            "    if (!e) e = RC_RESOLVE(RCS_%s, \"%s\", 0x%08Xu);\n"
            "    return e;\n"
            "}" % (n, n, n, end))
    fracos |= set(k for _, k in tabela if k not in simb.funcs_rc)
    fracos -= fortes
    for n in sorted(fortes | fracos):
        if n in simb.funcs_rc:
            continue
        # nome C próprio (RCS_), o do símbolo só no __asm__: não colide com
        # as funções embutidas do gcc (strcmp...) nem com os registradores
        o.append('extern char RCS_%s[] __asm__("%s")%s;' % (
            n, n, " __attribute__((weak))" if n in fracos else ""))
    o.append("")
    for f, _ in corpos:
        o.append("static void rc_%s(void);" % f.nome)
        o.append("u32 %s(u32, u32, u32, u32, u32, u32, u32, u32);" % f.nome)
    o.append("")
    # tabela única do overlay, em ordem de endereço do PS1 (busca binária)
    o.append("static const RcCandidato rc_tabela[] = {")
    for a, k in sorted(tabela):
        o.append("    {0x%08Xu, %s}," % (a, k if k in simb.funcs_rc else "RCS_" + k))
    if not tabela:
        o.append("    {0, 0},")
    o.append("};")
    o.append("#define RC_TABELA_N %d" % len(tabela))
    o.append("")
    o.append("static __attribute__((noinline, unused)) u32 rc_resolver(const void* s, const char* n, u32 ps1) {")
    o.append("    return s ? RC_END(s) : rc_apelido(n, ps1, rc_tabela, RC_TABELA_N);")
    o.append("}")
    o.append("#define RC_RESOLVE(s, n, ps1) rc_resolver((s), (n), (ps1))")
    o += acessos
    o.append("")
    regs_locais = [r for r in REGS if r not in ("zero",)]
    for f, linhas in corpos:
        o.append("static void rc_%s(void) {" % f.nome)
        ini = []
        for r in regs_locais:
            if r in ("a0", "a1", "a2", "a3", "sp"):
                ini.append("%s = rc.%s" % (r, r))
            else:
                ini.append("%s = 0" % r)
        o.append("    u32 " + ", ".join(ini) + ";")
        o.append("    u32 hi = 0, lo = 0, sa_;")
        # lui + uso do %lo na linha seguinte: o símbolo (S_xxx, uma chamada)
        # é resolvido uma vez só. Só vale para linhas vizinhas (sem rótulo
        # nem desvio entre elas), então sa_ ainda é o valor do lui.
        linhas = list(linhas)
        for k in range(len(linhas) - 1):
            m = re.match(r"^(\w+) = RC_HI\((.*S_.*)\);$", linhas[k])
            # uma chamada S_xxx() só na expressão (nomes com "S_" no meio,
            # como S_g_POS_X, não contam como segunda)
            if not m or len(re.findall(r"\bS_\w+\(\)", m.group(2))) != 1:
                continue
            lo = "RC_LO(%s)" % m.group(2)
            if lo in linhas[k + 1]:
                linhas[k] = "sa_ = %s; %s = RC_HI(sa_);" % (m.group(2), m.group(1))
                linhas[k + 1] = linhas[k + 1].replace(lo, "RC_LO(sa_)")
        for l in linhas:
            o.append("    " + l)
        o.append("    RC_RET;")
        o.append("}")
        o.append("u32 %s(u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7) {" % f.nome)
        o.append("    return rc_entrar(rc_%s, a0, a1, a2, a3, a4, a5, a6, a7);" % f.nome)
        o.append("}")
        o.append("")
    gravar(os.path.join(saida, "rc_%s.c" % nome), "\n".join(o) + "\n")

    # --- dados que só o assembly define ---
    d = ["# Gerado por recomp.py (dados do overlay %s que só existem em assembly)" % nome,
         ".set noreorder", ""]
    arqs_dados = []
    # faixas de dados em assembly para as cenas (CutscenePcAlloc, como os
    # src/pc/stages/stage_*.c fazem à mão): os roteiros das cenas guardam
    # endereços do PS1. Cada arquivo de dados sai com o layout do PS1, então
    # uma faixa por arquivo: do 1º rótulo até o começo do segmento seguinte.
    m = re.search(r"^\s*vram:\s*(0x[0-9A-Fa-f]+)", open(yaml, encoding="utf-8").read(), re.M)
    vram = int(m.group(1), 16) if m else None
    cenas = []
    for j, (off, tipo, n) in enumerate(segs):
        if tipo in ("data", "rodata", "bss", "sbss", "sdata"):
            # tipo sem ponto = vem do assembly (com ponto = do .c); o arquivo
            # do splat tem o nome do segmento ou, sem nome, o offset
            arq = os.path.join(asmd, "data", "%s.%s.s" % (n or "%X" % off, tipo))
            if os.path.exists(arq):
                arqs_dados.append(arq)
                texto = open(arq, encoding="utf-8").read()
                d.append("# %s" % os.path.relpath(arq, raiz))
                d.append(converter_dados(texto))
                prox = [o for o, _, _ in segs[j + 1:] if o > off]
                r = re.search(r"^\s*(?:glabel|dlabel)\s+(\S+)\s*\n\s*/\*\s*[0-9A-F]+\s+([0-9A-F]{8})\b",
                              texto, re.M)
                if tipo == "data" and r and (vram is None or not prox):
                    print("AVISO: %s sem faixa de cena (sem vram ou é o último "
                          "segmento)" % os.path.relpath(arq, raiz), file=sys.stderr)
                if tipo == "data" and vram is not None and prox and r:
                    ini = int(r.group(2), 16)
                    fim = vram + prox[0]
                    if vram + off <= ini < fim:
                        cenas.append((r.group(1), ini, fim - ini))
    for pasta, f in asm_funcs:
        # o splat põe no .s da função o rodata dela (jtbl, constantes)
        arq = os.path.join(asmd, "nonmatchings", pasta.split("nonmatchings/")[-1], f + ".s")
        partes = re.split(r"^(\.section\s+\S+.*)$", open(arq, encoding="utf-8").read(), flags=re.M)
        for k in range(1, len(partes), 2):
            if ".text" in partes[k]:
                continue
            d.append("# %s (%s)" % (os.path.relpath(arq, raiz), partes[k].strip()))
            d.append(converter_dados(partes[k] + "\n" + partes[k + 1]))
    for pasta, r in asm_rodata:
        arq = os.path.join(asmd, "nonmatchings", pasta.split("nonmatchings/")[-1], r + ".s")
        if not os.path.exists(arq):
            raise Erro("sem o .s do rodata %s (%s)" % (r, arq))
        d.append("# %s" % os.path.relpath(arq, raiz))
        d.append(converter_dados(open(arq, encoding="utf-8").read()))
    texto_d = "\n".join(d)
    eqs = ["# apelidos (apelidos.txt) usados nos dados"]
    for k, (base, off) in sorted(apelidos.items()):
        if re.search(r"\b%s\b" % re.escape(k), texto_d):
            eqs.append(".set %s, %s %s 0x%X" % (k, base, "-" if off < 0 else "+", abs(off)))
    gravar(os.path.join(saida, "dados_%s.s" % nome),
        "\n".join(d[:3] + eqs + d[3:]) + "\n")

    # entrada do overlay (Psyz_ModuleStart), como as de src/pc/stages e
    # src/pc/bosses: copia o cabeçalho do overlay e aponta as tabelas
    cab = open(os.path.join(src, "header.c"), encoding="utf-8").read()
    m = re.search(r"^\s*(AbbreviatedOverlay2?|Overlay)\s+(\w+)\s*=", cab, re.M)
    if not m:
        raise Erro("header.c sem o Overlay")
    e = ["// Gerado por recomp.py: entrada do overlay %s no PS2." % nome,
         "#include <psyz/module.h>",
         "#include <game.h>",
         "#include <stage.h>",
         "#include <string.h>",
         "#include <stdio.h>",
         "extern %s %s;" % (m.group(1), m.group(2)),
         "extern PfnEntityUpdate EntityUpdates[] __attribute__((weak));",
         "extern LayoutEntity* entityLayoutHorizontal[] __attribute__((weak));",
         "extern LayoutEntity* entityLayoutVertical[] __attribute__((weak));",
         "extern PfnEntityUpdate* PfnEntityUpdates;",
         '#include "%s"' % os.path.normpath(os.path.join(raiz, "src", "pc", "pc.h")),
         "extern LayoutEntity** g_pStObjLayoutHorizontal;",
         "extern LayoutEntity** g_pStObjLayoutVertical;",
         # falas traduzidas (TRADUCAO=1: ferramentas/traducao/cenas.py gera o
         # cena_pt_<overlay>.h na pasta cenas_pt do build)
         '#if defined(SOTN_TRADUCAO) && __has_include("cena_pt_%s.h")' % nome,
         '#include "cena_pt_%s.h"' % nome,
         "#endif",
         ""]
    # dados de cena definidos em C (cenas.txt)
    arq_cenas = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cenas.txt")
    with open(arq_cenas, encoding="utf-8") as f:
        linhas_cenas = f.readlines()
    for k, l in enumerate(linhas_cenas):
        l = l.split("#")[0].split()
        if not l:
            continue
        try:
            if len(l) != 4:
                raise ValueError
            c = (l[1], int(l[2], 16), int(l[3], 16))
            if c[2] <= 0:
                raise ValueError
        except ValueError:
            raise Erro("cenas.txt:%d: esperado 'overlay símbolo endereço tamanho' "
                       "(hexadecimal, tamanho > 0)" % (k + 1))
        if l[0] == nome:
            cenas.append(c)
    # o jogo compara os endereços sem os 4 bits de cima (CutsceneAddrToPc)
    cenas.sort(key=lambda c: c[1] & 0x0FFFFFFF)
    for a, b in zip(cenas, cenas[1:]):
        if (a[1] & 0x0FFFFFFF) + a[2] > (b[1] & 0x0FFFFFFF):
            raise Erro("faixas de cena sobrepostas: %s e %s (cenas.txt?)" % (a[0], b[0]))
    for k, (rot, ini, tam) in enumerate(cenas):
        e.append('extern char rc_cena_%d[] __asm__("%s");' % (k, rot))
    e.append("static const CutsceneSymbolRange rc_cenas[] = {")
    for k, (rot, ini, tam) in enumerate(cenas):
        e.append("    {rc_cena_%d, 0x%08Xu, 0x%Xu}, // %s" % (k, ini, tam, rot))
    if not cenas:
        e.append("    {0, 0, 0},")
    e += ["};",
         "",
         "void Psyz_ModuleStart(void* param) {",
         # como o PS1 (a DRA copia o cabeçalho do overlay para g_api.o)
         "    memcpy(param, &%s, sizeof(%s));" % (m.group(2), m.group(1)),
         "    if (EntityUpdates) {",
         "        PfnEntityUpdates = EntityUpdates;",
         "    }",
         "    if (entityLayoutHorizontal && entityLayoutVertical) {",
         "        g_pStObjLayoutHorizontal = entityLayoutHorizontal;",
         "        g_pStObjLayoutVertical = entityLayoutVertical;",
         "    }",
         "    CutscenePcAlloc(rc_cenas, %d);" % len(cenas),
         "#ifdef CENA_PT_REGISTRA",
         "    CENA_PT_REGISTRA();",
         "#endif",
         "}",
         "",
         "void Psyz_ModuleStop(void) {}"]
    gravar(os.path.join(saida, "entrada_%s.c" % nome), "\n".join(e) + "\n")

    # tudo o que foi lido: o CMake reconfigura (e o recomp.py roda de novo)
    # quando um deles muda
    deps = [yaml, os.path.join(os.path.dirname(os.path.abspath(__file__)), "apelidos.txt"),
            arq_cenas, arq_conhecidos]
    deps += [a for a in arqs if os.path.exists(a)] + fontes
    deps += [os.path.join(asmd, "nonmatchings", p.split("nonmatchings/")[-1], f + ".s") for p, f in asm_funcs]
    deps += [os.path.join(asmd, "nonmatchings", p.split("nonmatchings/")[-1], r + ".s") for p, r in asm_rodata]
    deps += [x for x in arqs_dados]
    gravar(os.path.join(saida, "deps.txt"),
        "".join(os.path.abspath(x) + "\n" for x in deps))

    gravar(os.path.join(saida, "fontes.txt"),
        "\n".join(os.path.relpath(c, raiz) for c in fontes) + "\n")

    # estáticos usados pelo assembly
    estaticos = []
    for c in fontes:
        t = open(c, encoding="utf-8").read()
        for n in set(simb.usados) | simb.nativas:
            if n in simb.apelidos:
                continue
            if re.search(r"^\s*static\b[^;(=]*\b%s\b" % re.escape(n), t, re.M):
                estaticos.append("%s (%s)" % (n, os.path.relpath(c, raiz)))
    print("%s: %d funções, %d instruções, %d símbolos, %d nativas%s%s" % (
        nome, len(funcoes), sum(len(f.ins) for f in funcoes), len(simb.usados),
        len(simb.nativas), ", GTE" if gte else "",
        ", %d endereços de cena" % ncenas if ncenas else ""))
    if estaticos:
        print("AVISO: static em C usado pelo assembly: " + ", ".join(estaticos))


if __name__ == "__main__":
    try:
        main()
    except Erro as e:
        sys.exit("recomp: " + str(e))
