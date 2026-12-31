# shellcheck shell=bash
# Funções comuns aos empacotadores (ps2_pacote.sh, ps2_pacote_teste.sh,
# ps2_criador.sh). Uso: AQUI=<pasta Codigo>; source "$AQUI/ferramentas/comum_pacote.sh"
# (relatório desembaraçar de 04/12: antes cada script tinha a sua cópia).

# Opções de teste e diagnóstico do ps2_compilar.sh, todas desligadas no build de
# entrega. Toda opção nova do ps2_compilar.sh tem de entrar aqui:
# conferir_opcoes recusa o empacotamento se faltar alguma.
OPCOES_TESTE=(AUTO_START=0 TRAPACAS=0 PS2_SOFTWARE=0 FORCAR_IOP=0 LOG_IMEDIATO=0
              SUJAR_RAM=0 CHECA_ALINHAMENTO=0 SEM_XA=0 SEM_SOM=0 SPU_SOFT=0 MONITOR=0 ESTAGIO= SAVE= KIT_TESTE_VIDEO=)
# gravada no ELF por ps2_main.c quando qualquer uma delas está ligada
MARCA_TESTE="SOTN-PS2 BUILD DE TESTE"
STRIP="${PS2DEV:-$HOME/ps2dev/ps2dev}/ee/bin/mips64r5900el-ps2-elf-strip"

# Toda opção ${X:-...} do ps2_compilar.sh (menos LOG e os caminhos do PS2SDK)
# está em OPCOES_TESTE?
conferir_opcoes() {
    local falta=() o
    for o in $(grep -oE '\$\{[A-Z_][A-Z0-9_]*:-' "$AQUI/ferramentas/ps2_compilar.sh" |
               sed 's/^\${//;s/:-$//' | sort -u); do
        case "$o" in LOG | PS2DEV | PS2SDK | TRADUCAO) continue ;; esac # não são de teste
        [[ " ${OPCOES_TESTE[*]} " == *" $o="* ]] || falta+=("$o")
    done
    if [ "${#falta[@]}" -gt 0 ]; then
        echo "ERRO: opção do ps2_compilar.sh fora de OPCOES_TESTE (comum_pacote.sh): ${falta[*]}"
        return 1
    fi
}

# compilar_limpo <LOG 0|1> <arquivo de saída> [VAR=valor ...]: build com as
# opções de teste zeradas (as VAR=valor dadas valem por cima, ex.: TRAPACAS=1)
compilar_limpo() {
    local log="$1" saida="$2"
    shift 2
    conferir_opcoes || return 1
    if ! env "${OPCOES_TESTE[@]}" "$@" LOG="$log" bash "$AQUI/ferramentas/ps2_compilar.sh" > "$saida" 2>&1; then
        grep -E " error|ERRO|FAILED" "$saida" | head -20 || true
        tail -20 "$saida"
        echo "ERRO: build (LOG=$log $*) falhou"
        return 1
    fi
}

# 0 se o ELF foi compilado com alguma opção de teste ou diagnóstico. As marcas
# antigas (pasta do cartão de teste, título do menu de trapaças, o estagio.txt
# que só o AUTO_START lê) pegam um ELF de teste de antes da V120, que ainda não
# grava a MARCA_TESTE (revisão).
elf_de_teste() {
    LC_ALL=C grep -q -a -F -e "$MARCA_TESTE" -e "SOTNTST" -e "== TRAPACAS ==" \
        -e "estagio.txt" "$1"
}

# "V119 (237cd9f)" (ou "V119 (237cd9f)+") da linha de versão gravada no ELF
versao_de() {
    { LC_ALL=C grep -a -o -E 'SOTN-PS2 V[0-9]+ \([0-9a-f]+\)\+?' "$1" || true; } |
        sed 's/^SOTN-PS2 //' | sort -u | head -1
}

# "pt" ou "en": idioma do jogo no ELF sem compressão (o título "Familiares"/"Familiars" do menu, na
# codificação 8x8 do jogo: ASCII - 0x20, fim 0xFF)
idioma_de() {
    python3 - "$1" <<'FIM'
import sys
e = open(sys.argv[1], "rb").read()
c = lambda t: bytes(ord(x) - 0x20 for x in t) + b"\xff"
pt, en = c("Familiares") in e, c("Familiars") in e
print("pt" if pt and not en else "en" if en and not pt else "?")
FIM
}

tirar_simbolos() { "$STRIP" -o "$2" "$1"; }
