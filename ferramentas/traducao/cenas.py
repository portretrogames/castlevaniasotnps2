#!/usr/bin/env python3
# Scripts das cenas em português (docs/TRADUCAO.md). O script inglês (o .h que
# o sotn-assets gera em src/<st|boss>/<x>/gen/) continua no jogo; este gera, por
# estágio, um .h com o script traduzido e o mapa de posições inglês->português
# que o CutscenePcTraduz (src/pc/cutscene_pc.c, patch) usa. Assim o texto pode
# mudar de tamanho: os eventos e os endereços continuam os do bloco inglês.
#
#   python3 cenas.py lista [estágio...]      # falas em inglês (para traduzir)
#   python3 cenas.py gera <pasta de saída>   # um cena_pt_<estágio>.h por estágio
# As falas: ps2/traducao/pt-br/cenas.tsv ("inglês<TAB>português"; "|" no
# português quebra a linha). "st0:inglês" vale só naquele estágio (pedaços
# curtos de fala, como "by ", mudam de sentido de uma cena para outra).
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pt8x8  # noqa: E402

AQUI = Path(__file__).resolve().parents[2]  # Codigo/
DECOMP = AQUI / "referencia/sotn-decomp"
TSV = AQUI / "ps2/traducao/pt-br/cenas.tsv"

# estágio -> [(cabeçalho do script, nome do vetor no C que começa com ele)]
# (o .c do port que registra: src/pc/stages/stage_<x>.c ou src/pc/bosses/boss_<x>.c)
CENAS = {
    "st0": [("src/st/st0/gen/cutscene_script_psx.h", "cutscene_script")],
    "nz0": [("src/st/nz0/gen/cutscene_data.h", "cutscene_data")],
    "lib": [("src/st/lib/gen/cutscene_data.h", "cutscene_data")],
    "no3": [("src/st/no3/gen/cutscene_data.h", "cutscene_data")],
    "rcen": [("src/st/rcen/gen/cutscene_script_psx.h", "cutscene_script")],
    "dre": [("src/st/dre/gen/cutscene_script_psx.h", "cutscene_script")],
    "cen": [("src/st/cen/gen/cutscene_data.h", "cutscene_data")],
    "top": [("src/st/top/gen/cutscene_data.h", "cutscene_data")],
    "dai": [("src/st/dai/gen/cutscene_script_psx.h", "cutscene_script")],
    "no4": [("src/st/no4/gen/cutscene_data_ferryman_left_psx.h", "cutscene_data_ferryman_left"),
            ("src/st/no4/gen/cutscene_data_ferryman_right_psx.h", "cutscene_data_ferryman_right")],
    "sel": [("src/st/sel/gen/us/cutscene_endings.h", "cutscene_endings")],
    "bo5": [("src/boss/bo5/gen/cutscene_script_psx.h", "cutscene_script")],
    "mar": [("src/boss/mar/gen/cutscene_data.h", "cutscene_data")],
    # chefes ainda em assembly ("arquivo.s:rótulo"; registra o entrada_<x>.c
    # que o ps2/ferramentas/recomp/recomp.py gera)
    "bo6": [(f"asm/us/boss/bo6/data/303C.data.s:cutscene_script_{k}", "") for k in range(3)],
    "rbo6": [(f"asm/us/boss/rbo6/data/171C.data.s:cutscene_{k}", "") for k in (1, 3)],
    # o leitor destes também é assembly (lê os bytes sem o CS_LE): a ponte
    # rc_ponte_SetCutsceneScript (src/boss/<x>/e_cutscene_dialogue.c) começa
    # no script traduzido. Só serve sem salto dentro do script (SEM_SALTO).
    "bo2": [("asm/us/boss/bo2/data/1850.data.s:D_us_80181CCC", "")],
    "rbo2": [("asm/us/boss/rbo2/data/17BC.data.s:D_us_80181878", "")],
}
SEM_SALTO = {"bo2", "rbo2"}

# bytes de cada op (include/cutscene.h)
TAMANHO = {
    "END_CUTSCENE": 1, "LINE_BREAK": 1, "SET_SPEED": 2, "SET_WAIT": 2,
    "HIDE_DIALOG": 1, "SET_PORTRAIT": 3, "NEXT_DIALOG": 1, "SET_POS": 3,
    "CLOSE_DIALOG": 1, "PLAY_SOUND": 3, "WAIT_FOR_SOUND": 1,
    "SCRIPT_UNKNOWN_11": 1, "SET_EVENTS": 5, "SCRIPT_SWITCH": 5,
    "SCRIPT_UNKNOWN_13": 1, "SCRIPT_UNKNOWN_15": 5, "WAIT_FOR_FLAG": 2,
    "SET_FLAG": 2, "STOP_EVENTS": 1, "LOAD_PORTRAIT": 6,
    "SCRIPT_UNKNOWN_20": 3, "SCRIPT_UNKNOWN_21": 1, "SCRIPT_UNKNOWN_22": 2,
    "SCRIPT_UNKNOWN_23": 1, "WAIT_FOR_FLAG_RESET": 2, "SCRIPT_CASE": 4,
    "END_CREDITS": 1, "CREDITS_SUBTEXT": 2, "CREDITS_ENTRY": 2,
    "CREDITS_SECTION": 2,
}
RX_CHAR = re.compile(r"'(\\.|[^'\\])'")
ESC = {"\\'": "'", "\\\\": "\\", '\\"': '"', "\\n": "\n"}


OPS = ["END_CUTSCENE", "LINE_BREAK", "SET_SPEED", "SET_WAIT", "HIDE_DIALOG",
       "SET_PORTRAIT", "NEXT_DIALOG", "SET_POS", "CLOSE_DIALOG", "PLAY_SOUND",
       "WAIT_FOR_SOUND", "SCRIPT_UNKNOWN_11", "SET_EVENTS", "SCRIPT_UNKNOWN_13",
       "SCRIPT_SWITCH", "SCRIPT_UNKNOWN_15", "WAIT_FOR_FLAG", "SET_FLAG",
       "STOP_EVENTS", "LOAD_PORTRAIT", "SCRIPT_UNKNOWN_20", "SCRIPT_UNKNOWN_21",
       "SCRIPT_UNKNOWN_22", "SCRIPT_UNKNOWN_23", "WAIT_FOR_FLAG_RESET"]


def bytes_asm(s, rotulo):
    """Os bytes de um rótulo do .s do splat (glabel ... .size)."""
    out, dentro = bytearray(), False
    for lin in (DECOMP / s).read_text(encoding="utf-8").split("\n"):
        if re.match(rf"\s*(glabel|dlabel)\s+{re.escape(rotulo)}\s*$", lin):
            dentro = True
            continue
        if dentro and re.match(rf"\s*\.size\s+{re.escape(rotulo)}\b", lin):
            return bytes(out)
        if dentro:
            m = re.search(r"\.(word|short|half|byte)\s+(0x[0-9A-Fa-f]+|\d+)\s*$", lin)
            if m:
                n = {"word": 4, "short": 2, "half": 2, "byte": 1}[m.group(1)]
                out += int(m.group(2), 0).to_bytes(n, "little")
            elif re.search(r"\.(word|short|half|byte|ascii|asciz|space|skip|zero|fill|2byte|4byte|align|balign|incbin)\b", lin):
                raise SystemExit(f"{s}: {rotulo}: linha de dados que não sei ler: {lin.strip()}")
    raise SystemExit(f"{s}: sem o rótulo {rotulo} (ou sem .size)")


def linhas_asm(s, rotulo):
    """O mesmo de linhas_script, para os scripts que só existem nos dados em
    assembly (chefes ainda em assembly: bo6, rbo6). Ops como bytes crus com o
    nome num comentário; texto = bytes de 0x20 a 0x7E fora dos argumentos."""
    b, i, out, base = bytes_asm(s, rotulo), 0, [], None
    hexa = lambda x: ",".join(f"0x{v:02x}" for v in x) + ","
    while i < len(b):
        c = b[i]
        if 0x20 <= c < 0x7F:
            j = i
            while j < len(b) and 0x20 <= b[j] < 0x7F:
                j += 1
            texto = b[i:j].decode("ascii")
            out.append(("TEXT", ",".join(c_texto(texto)) + ",", j - i, texto))
            i = j
        elif c >= 0x20 or c >= len(OPS):
            out.append(("BYTES", hexa(b[i:i + 1]), 1, None))
            i += 1
        else:
            n = TAMANHO[OPS[c]]
            if i + n > len(b):
                raise SystemExit(f"{s}: {rotulo}: {OPS[c]} cortado no fim do rótulo")
            out.append(("OP", f"/*{OPS[c]}*/ " + hexa(b[i:i + n]), n, None))
            i += n
            if OPS[c] == "SCRIPT_SWITCH":
                # depois vem a tabela de destinos (4 bytes cada, o leitor soma
                # índice * 4): vai inteira como dados. Fim da tabela: a 1ª
                # entrada que não aponta para dentro deste script.
                if base is None:
                    base = endereco(s, rotulo)
                j = i
                while j + 4 <= len(b) and 0 <= ender4(b[j:j + 4]) - base < len(b):
                    j += 4
                if j == i:
                    raise SystemExit(f"{s}: {rotulo}: SCRIPT_SWITCH sem tabela de destinos")
                out.append(("BYTES", "/*destinos*/ " + hexa(b[i:j]), j - i, None))
                i = j
            # depois do fim pode vir outro script (bo6 cutscene_script_2); fim
            # seguido de zero é o fim de verdade: o resto do rótulo são outros
            # dados que o splat juntou (rbo6 cutscene_3)
            if c == 0 and (i >= len(b) or b[i] == 0):
                break
    return out


def endereco(s, rotulo):
    """Endereço do rótulo (20 bits de baixo, como os do script) no .s."""
    txt = (DECOMP / s).read_text(encoding="utf-8")
    m = re.search(rf"^\s*(?:glabel|dlabel)\s+{re.escape(rotulo)}\s*\n(?:.*\n){{0,2}}?"
                  r"\s*/\*\s*[0-9A-Fa-f]+\s+([0-9A-Fa-f]{8})", txt, re.M)
    if not m:
        raise SystemExit(f"{s}: sem o endereço de {rotulo}")
    return int(m.group(1), 16) & 0xFFFFF


def ender4(a):
    """4 bytes de endereço do script: o leitor faz ptr = ptr << 4 | byte."""
    p = a[0]
    for x in a[1:]:
        p = (p << 4) | x
    return p


def confere_saltos(h, linhas):
    """Os destinos dos saltos (tabela do SCRIPT_SWITCH, SCRIPT_UNKNOWN_15)
    precisam cair num começo de linha do mapa (senão o CutscenePcTraduz leva
    para o meio de uma fala traduzida). Endereço: 4 bytes que se sobrepõem
    em 4 bits cada (o leitor faz ptr = ptr << 4 | byte)."""
    base = endereco(*h.split(":", 1))
    pos, comecos, alvos = 0, set(), []
    for tipo, t, n, _ in linhas:
        if tipo != "BYTES":  # só começo de op ou de texto (nunca dados)
            comecos.add(pos)
        bs = [int(v, 16) for v in re.findall(r"0x([0-9a-f]{2})", t)] if tipo != "TEXT" else []
        if nome_op(t) == "SCRIPT_UNKNOWN_15":
            alvos.append(bs[1:5])
        elif t.startswith("/*destinos*/"):
            alvos += [bs[k:k + 4] for k in range(0, len(bs), 4)]
        pos += n
    for a in alvos:
        p = ender4(a)
        if p - base not in comecos:
            raise SystemExit(f"{h}: salto para {p - base} fora de um começo de op")


def nome_op(t):
    m = re.match(r"(?:/\*)?([A-Z_0-9]+)", t)
    return m.group(1) if m else ""


def linhas_script(h):
    """[(tipo, texto da linha, bytes, texto inglês ou None)]"""
    if ":" in h:  # "arquivo.s:rótulo"
        return linhas_asm(*h.split(":", 1))
    out = []
    for lin in (DECOMP / h).read_text(encoding="utf-8").split("\n"):
        t = lin.strip()
        if not t or t.startswith("//") or t.startswith("#"):
            continue
        if t.startswith("'"):
            chars = RX_CHAR.findall(t)
            texto = "".join(ESC.get(c, c) for c in chars)
            out.append(("TEXT", t, len(chars), texto))
            continue
        m = re.match(r"([A-Z_0-9]+)\(", t)
        if m:
            if m.group(1) not in TAMANHO:
                raise SystemExit(f"{h}: op sem tamanho conhecido: {t}")
            out.append(("OP", t, TAMANHO[m.group(1)], None))
            continue
        n = len([x for x in t.rstrip(",").split(",") if x.strip()])
        out.append(("BYTES", t, n, None))
    return out


def tabela():
    tab = {}
    if TSV.exists():
        for n, lin in enumerate(TSV.read_text(encoding="utf-8").split("\n"), 1):
            if not lin.strip() or lin.startswith("#"):
                continue
            if "\t" not in lin:
                raise SystemExit(f"{TSV}:{n}: sem TAB")
            en, pt = lin.split("\t", 1)
            if pt:
                if en in tab and tab[en] != pt:
                    raise SystemExit(f"{TSV}:{n}: {en!r} traduzido de dois jeitos")
                tab[en] = pt
    return tab


def c_texto(texto, desloca=0x20):
    """Uma linha de texto em português como elementos do vetor C. Nas cenas o
    byte da letra acentuada é a célula da fonte 8x8 + 0x20; nos créditos, a
    célula (o credits.c do port leva para a letra 12x16)."""
    el = []
    for c in texto:
        cel = pt8x8.celula(c)
        if cel is not None:
            el.append(f"0x{cel + desloca:02x}")
        elif ord(c) < 0x20 or ord(c) >= 0x80:
            raise SystemExit(f"letra sem lugar na fonte 8x8: {c!r} em {texto!r}")
        elif c in "'\\":
            el.append(f"'\\{c}'")
        else:
            el.append(f"'{c}'")
    return el


LARGURA = 24  # letras por linha da caixa de diálogo (192 pontos, letras de até 8)


def confere_linha(est, linha):
    """A linha inteira da caixa (os pedaços entre as pausas da voz somados)."""
    if len(linha) > LARGURA:
        print(f"aviso: {est}: linha com {len(linha)} letras (máx. {LARGURA}): {linha!r}")


def gera(saida):
    tab = tabela()
    saida = Path(saida)
    saida.mkdir(parents=True, exist_ok=True)
    for est, scripts in CENAS.items():
        txt = [f"// Gerado por ferramentas/traducao/cenas.py (ps2/traducao/pt-br/cenas.tsv).",
               "#include <cutscene.h>"]
        regs = []
        for h, sym in scripts:
            en_pos = pt_pos = 0
            mapa, corpo, faltam, linha = [], [], 0, ""
            if ":" in h:
                confere_saltos(h, linhas_script(h))
            for tipo, t, n, texto in linhas_script(h):
                if est in SEM_SALTO and nome_op(t) in ("SCRIPT_SWITCH", "SCRIPT_UNKNOWN_15"):
                    raise SystemExit(f"{est}: {h} salta dentro do script; o leitor em "
                                     "assembly não passa pelo mapa (ver SEM_SALTO)")
                mapa.append((en_pos, pt_pos))
                chave = f"{est}:{texto}" if f"{est}:{texto}" in tab else texto
                if tipo == "TEXT" and chave in tab:
                    for i, p in enumerate(tab[chave].split("|")):
                        if i:
                            confere_linha(est, linha)
                            linha = ""
                            corpo.append("LINE_BREAK(),")
                            pt_pos += 1
                        el = c_texto(p)
                        if el:
                            corpo.append(",".join(el) + ",")
                        pt_pos += len(el)
                        linha += p
                else:
                    if tipo == "TEXT":
                        faltam += 1
                        linha += texto
                    elif tipo != "BYTES" and nome_op(t) not in (
                            "SET_WAIT", "SET_SPEED", "PLAY_SOUND", "WAIT_FOR_SOUND"):
                        # LINE_BREAK, NEXT_DIALOG, CLOSE...: acabou a linha da caixa
                        confere_linha(est, linha)
                        linha = ""
                    corpo.append(t)
                    pt_pos += n
                en_pos += n
            if en_pos > 0xFFFF or pt_pos > 0xFFFF:
                raise SystemExit(f"{est}: script grande demais para o mapa de 16 bits")
            if ":" in h:  # dados em assembly: o nome C é outro, o rótulo vai no __asm__
                sym = h.split(":", 1)[1]
                en = f"cena_en_{sym}"
                ext = f'extern u8 {en}[] __asm__("{sym}");'
            else:
                en = sym
                ext = f"extern u8 {sym}[];"
            txt += [f"// {h}: {faltam} fala(s) sem tradução",
                    ext,
                    f"static u8 cena_pt_{sym}[] = {{", "// clang-format off", *corpo, "};",
                    f"static const u16 cena_pt_{sym}_mapa[] = {{"
                    + ",".join(f"{a},{b}" for a, b in mapa) + "};"]
            regs.append(f"CutscenePcTraducao({en}, {en_pos}, cena_pt_{sym}, "
                        f"cena_pt_{sym}_mapa, {len(mapa)})")
            print(f"cenas: {est} {sym}: {en_pos} -> {pt_pos} bytes, {faltam} fala(s) sem tradução")
        txt.append("#define CENA_PT_REGISTRA() (" + ", ".join(regs) + ")")
        (saida / f"cena_pt_{est}.h").write_text("\n".join(txt) + "\n", encoding="utf-8")


PROLOGO = AQUI / "ps2/traducao/pt-br/prologo.txt"
PROLOGO_LARGURA = 103  # a linha mais larga do inglês
PROLOGO_CENTRO = 108   # o inglês centraliza perto disto (x da linha = (108 - largura) / 2)


def prologo(saida):
    """prologo_pt.h: o texto que sobe no começo (src/st/st0/3101C_psx.c).
    Fim de linha = 1 + x da próxima, fim de parágrafo = 2 + x da próxima,
    fim do texto = 0. Acentos: o mesmo código da fonte 8x8 (0xB1+n), que o
    func_801B11E8 (patch) leva para a letra 12x16 0xF040+n."""
    if not PROLOGO.exists():
        return
    linhas = [l for l in PROLOGO.read_text(encoding="utf-8").split("\n") if not l.startswith("#")]
    while linhas and not linhas[-1].strip():
        linhas.pop()
    def largura(t):
        return sum(2 if c == " " else 3 for c in t)
    def byte(c):
        cel = pt8x8.celula(c)
        if cel is not None:
            return f"\\{cel:03o}"  # octal: "\\xBCa" leria o "a" como hexa
        if not (c.isascii() and (c.isalnum() or c in " ,.'")):
            raise SystemExit(f"prologo.txt: sinal sem lugar no prólogo: {c!r}")
        return "\\'" if c == "'" else c
    primeira = next((k for k, l in enumerate(linhas) if l), None)
    if primeira is not None:
        if primeira + 1 < len(linhas) and not linhas[primeira + 1]:
            raise SystemExit("prologo.txt: a 1ª linha não pode fechar parágrafo (o jogo lê até o código 1)")
        if sum(1 for c in linhas[primeira] if c != " ") > 48:
            raise SystemExit("prologo.txt: a 1ª linha passa de 48 letras (buffer do jogo)")
    partes, i = [], 0
    while i < len(linhas):
        t = linhas[i]
        if not t:
            i += 1
            continue
        if largura(t) > PROLOGO_LARGURA:
            print(f"aviso: prólogo: linha larga demais ({largura(t)} > {PROLOGO_LARGURA}): {t!r}")
        # próxima linha com texto, e se há parágrafo no meio
        j, paragrafo = i + 1, False
        while j < len(linhas) and not linhas[j]:
            paragrafo, j = True, j + 1
        txt = "".join(byte(c) for c in t)
        if j < len(linhas):
            x = max(0, round((PROLOGO_CENTRO - largura(linhas[j])) / 2))
            txt += f"\\{2 if paragrafo else 1:03o}\\{x:03o}"
        partes.append(f'    "{txt}"')
        i = j
    (Path(saida) / "prologo_pt.h").write_text(
        "// Gerado por ferramentas/traducao/cenas.py de ps2/traducao/pt-br/prologo.txt\n"
        "static char prologue_script_pt[] =\n" + "\n".join(partes) + ";\n", encoding="utf-8")
    print(f"cenas: prólogo: {len(partes)} linhas")


CREDITOS = "src/st/sel/gen/us/credits.h"


CREDITOS_CENTRO = 84  # o inglês centraliza perto disto (em palavras da VRAM; letra = 3)


def creditos(saida, tab):
    """creditos_pt.h: os créditos (SEL) com os títulos traduzidos ("cred:..."
    no cenas.tsv). Os créditos são lidos do começo ao fim, sem endereço para
    dentro: dá para trocar o vetor inteiro (src/st/sel/cutscene_data.c).
    O leitor (credits.c) lê byte com 0x80 como Shift-JIS de 2 bytes: a letra
    acentuada vai como 0xF0, 0x40+n (a 12x16 do PtGlifo). O X de cada linha é
    o número da op logo antes dela: recalculado para centralizar."""
    corpo, faltam = [], 0
    for tipo, t, n, texto in linhas_script(CREDITOS):
        chave = f"cred:{texto}"
        if tipo == "TEXT" and chave in tab:
            pt = tab[chave]
            if len(pt) > 24:
                print(f"aviso: créditos: linha com {len(pt)} letras (máx. 24): {pt!r}")
            el = []
            for c in pt:
                cel = pt8x8.celula(c)
                if cel is not None:
                    el += ["0xf0", f"0x{0x40 + cel - pt8x8.PRIMEIRA:02x}"]
                elif c.isascii() and 0x20 <= ord(c) < 0x7f:
                    el.append("'\\''" if c == "'" else "'\\\\'" if c == "\\" else f"'{c}'")
                else:
                    raise SystemExit(f"créditos: letra sem lugar: {c!r} em {pt!r}")
            m = re.match(r"(CREDITS_[A-Z]+)\((\d+)\),$", corpo[-1] if corpo else "")
            if m:
                largura = 3 * len(pt)
                x = int(m.group(2))
                for _ in range(2):  # o salto de 8 entre as páginas de textura
                    total = largura + (8 if x + largura > 0x38 else 0)
                    x = max(0, round((CREDITOS_CENTRO - total) / 2))
                corpo[-1] = f"{m.group(1)}({x}),"
            corpo.append(",".join(el) + ",")
        else:
            if tipo == "TEXT" and re.search(r"[a-z]", texto or ""):
                faltam += 1
            corpo.append(t)
    (Path(saida) / "creditos_pt.h").write_text(
        "// Gerado por ferramentas/traducao/cenas.py (créditos, ps2/traducao/pt-br/cenas.tsv)\n"
        "// clang-format off\n" + "\n".join(corpo) + "\n", encoding="utf-8")
    print(f"cenas: créditos: {faltam} título(s) sem tradução")


def lista(estagios):
    for est, scripts in CENAS.items():
        if estagios and est not in estagios:
            continue
        for h, _ in scripts:
            print(f"# ---- {est} ({h}) ----")
            for tipo, _, _, texto in linhas_script(h):
                if tipo == "TEXT":
                    print(f"{est}:{texto}\t")


if __name__ == "__main__":
    if len(sys.argv) >= 2 and sys.argv[1] == "lista":
        lista(sys.argv[2:])
    elif len(sys.argv) == 2 and sys.argv[1] == "creditos":
        for tipo, _, _, texto in linhas_script(CREDITOS):
            if tipo == "TEXT" and re.search(r"[a-z(]", texto):
                print(f"cred:{texto}\t")
    elif len(sys.argv) == 3 and sys.argv[1] == "gera":
        gera(sys.argv[2])
        prologo(sys.argv[2])
        creditos(sys.argv[2], tabela())
    else:
        print(__doc__ or "uso: cenas.py lista|gera <pasta>")
        sys.exit(2)
