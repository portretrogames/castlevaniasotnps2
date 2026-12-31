#!/usr/bin/env bash
# Pacote pelo criador comum do kit (kit/ferramentas/criador, 0.13): o mesmo que o
# "make pacote" / "make iso" do Tekken 3.
#
# Uso: bash ferramentas/ps2_criador.sh [--sem-compilar] [--iso] [--elfs <inglês.elf> <português.elf>]
#   Duas edições (criador.json, "edicoes"): inglês (ps2/teste/sotn.elf) e português
#   (ps2/teste/sotn_pt.elf, TRADUCAO=1). --sem-compilar usa os dois que já estão lá;
#   --elfs usa estes (os sotn_dados.elf de uma versão já testada).
#   saída: "ELF OU ISO TESTE/CRIADOR/" com APPS/SOTN (sem o jogo) e
#          Criar_CastlevaniaSOTN_PS2.html (a página do jogador)
#   --iso: também as duas ISOs para o OPL com o disco de ../ROM em
#          "ELF OU ISO TESTE/CD/SOTN_000.01.Castlevania SOTN (port nativo).iso"
#          (TESTE: a ISO tem o jogo, nunca no git nem no GitHub). ISO_DATA=2026-12-04T12:00:00Z fixa a data.
#
# O ELF do criador é o sem compressão (o mesmo do sotn_dados.elf): ele tem os
# overlays e relê o .data deles de si mesmo, então não precisa do sotn_dados.elf
# ao lado. O criador comum ainda leva um ELF só (proposta de --extra no kit).
# O ps2_pacote.sh antigo (sotn.elf comprimido + sotn_dados.elf + sotn_log.elf)
# continua como está.
set -euo pipefail

AQUI="$(cd "$(dirname "$0")/.." && pwd)"   # Codigo/
RAIZ="$(cd "$AQUI/.." && pwd)"
CRIADOR="$AQUI/kit/ferramentas/criador"
CFG="$AQUI/ps2/criador/criador.json"
LEIA="$AQUI/ps2/criador/LEIA-ME.txt"
SAIDA="$RAIZ/ELF OU ISO TESTE/CRIADOR"
ROM="$RAIZ/ROM"

COMPILAR=1 ISO=0
ELF_EN="$AQUI/ps2/teste/sotn.elf" ELF_PT="$AQUI/ps2/teste/sotn_pt.elf"
while [ $# -gt 0 ]; do
    a="$1"; shift
    case "$a" in
        --elfs) [ $# -ge 2 ] || { echo "--elfs <inglês.elf> <português.elf>"; exit 1; }
                ELF_EN="$1" ELF_PT="$2" COMPILAR=0; shift 2 ;;
        --sem-compilar) COMPILAR=0 ;;
        --iso) ISO=1 ;;
        *) echo "opção desconhecida: $a"; exit 1 ;;
    esac
done
command -v node >/dev/null || { echo "precisa do Node 20 ou mais novo (criador do kit)"; exit 1; }

# shellcheck source=ferramentas/comum_pacote.sh
source "$AQUI/ferramentas/comum_pacote.sh"
TMPD=$(mktemp -d)
trap 'rm -rf "$TMPD"' EXIT
if [ "$COMPILAR" = 1 ]; then
    # ambiente fixo (igual ao ps2_pacote.sh): nada de teste no ELF do jogador
    compilar_limpo 0 "$TMPD/pt.log" TRADUCAO=1 || exit 1
    cp "$AQUI/ps2/teste/sotn.elf" "$ELF_PT"
    compilar_limpo 0 "$TMPD/jogo.log" TRADUCAO=0 || exit 1   # por último: ps2/teste/sotn.elf fica em inglês
fi
for par in "en:$ELF_EN" "pt:$ELF_PT"; do
    ed="${par%%:*}" e="${par#*:}"
    [ -f "$e" ] || { echo "ERRO: falta $e (rode sem --sem-compilar)"; exit 1; }
    if elf_de_teste "$e"; then
        echo "ERRO: $e é de um build de teste ou diagnóstico: rode sem --sem-compilar"
        exit 1
    fi
    # ELF de antes da V114 não acha o disco dentro da ISO (cdrom0:\DISK1.CUE;1)
    if ! LC_ALL=C grep -q -a "DISK1.CUE;1" "$e"; then
        echo "ERRO: $e é antigo ou comprimido (não roda de dentro da ISO)"
        exit 1
    fi
    [ "$(idioma_de "$e")" = "$ed" ] || { echo "ERRO: $e não é a edição '$ed'"; exit 1; }
    tirar_simbolos "$e" "$TMPD/sotn_$ed.elf"
done
VERSAO=$(versao_de "$TMPD/sotn_en.elf")
[ "$(versao_de "$TMPD/sotn_pt.elf")" = "$VERSAO" ] || { echo "ERRO: inglês e português de versões diferentes"; exit 1; }
VERSAO_CURTA="${VERSAO%% *}"
[[ "$VERSAO" == *+ ]] && VERSAO_CURTA+="+"
[ -n "$VERSAO_CURTA" ] || VERSAO_CURTA="sem-versao"

rm -rf "$SAIDA" && mkdir -p "$SAIDA"
node "$CRIADOR/criar.js" --config "$CFG" --elf "$TMPD/sotn_en.elf" --leia-me "$LEIA" --modo app --destino "$SAIDA"
python3 "$CRIADOR/montar_criador.py" --config "$CFG" --jogo-js "$AQUI/ps2/criador/jogo.js" \
    --elf "$TMPD/sotn_en.elf" --edicao "pt=$TMPD/sotn_pt.elf" --leia-me "$LEIA" --versao "$VERSAO_CURTA" \
    --saida "$SAIDA/Criar_CastlevaniaSOTN_PS2.html"
printf '%s\n' "${VERSAO:-sem versão}" > "$SAIDA/VERSAO.txt"
echo "versão: ${VERSAO:-sem versão}"
echo "pacote em: $SAIDA"

if [ "$ISO" = 1 ]; then
    F1="$ROM/Castlevania - Symphony of the Night (USA) (Track 1).bin"
    F2="$ROM/Castlevania - Symphony of the Night (USA) (Track 2).bin"
    [ -f "$F1" ] && [ -f "$F2" ] || { echo "ERRO: faltam as faixas do disco em $ROM"; exit 1; }
    for ed in en pt; do
        node "$CRIADOR/criar.js" --config "$CFG" --elf "$TMPD/sotn_$ed.elf" --edicao $ed --modo iso \
            --destino "$RAIZ/ELF OU ISO TESTE" ${ISO_DATA:+--data "$ISO_DATA"} \
            --jogo-js "$AQUI/ps2/criador/jogo.js" "$F1" "$F2"
    done
    echo "ISO de TESTE (tem o jogo: nunca no git nem no GitHub) em: $RAIZ/ELF OU ISO TESTE/CD/"
fi
