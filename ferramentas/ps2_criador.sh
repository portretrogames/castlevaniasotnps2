#!/usr/bin/env bash
# Pacote pelo criador comum do kit (kit/ferramentas/criador, 0.13): o mesmo que o
# "make pacote" / "make iso" do Tekken 3.
#
# Uso: bash ferramentas/ps2_criador.sh [--sem-compilar] [--iso]
#   saída: "ELF OU ISO TESTE/CRIADOR/" com APPS/SOTN (sem o jogo) e
#          Criar_CastlevaniaSOTN_PS2.html (a página do jogador)
#   --iso: também a ISO para o OPL com o disco de ../ROM em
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
for a in "$@"; do
    case "$a" in
        --sem-compilar) COMPILAR=0 ;;
        --iso) ISO=1 ;;
        *) echo "opção desconhecida: $a"; exit 1 ;;
    esac
done
command -v node >/dev/null || { echo "precisa do Node 20 ou mais novo (criador do kit)"; exit 1; }

TMPD=$(mktemp -d)
trap 'rm -rf "$TMPD"' EXIT
if [ "$COMPILAR" = 1 ]; then
    # ambiente fixo (igual ao ps2_pacote.sh): nada de teste no ELF do jogador
    env AUTO_START=0 PS2_SOFTWARE=0 FORCAR_IOP=0 LOG_IMEDIATO=0 SUJAR_RAM=0 CHECA_ALINHAMENTO=0 \
        SEM_XA=0 SEM_SOM=0 TRAPACAS=0 ESTAGIO= SAVE= LOG=0 \
        bash "$AQUI/ferramentas/ps2_compilar.sh" > "$TMPD/jogo.log" 2>&1 ||
        { grep -E " error|ERRO|FAILED" "$TMPD/jogo.log" | head -20; tail -20 "$TMPD/jogo.log"; exit 1; }
fi
ELF_TESTE="$AQUI/ps2/teste/sotn.elf"
[ -f "$ELF_TESTE" ] || { echo "ERRO: falta $ELF_TESTE"; exit 1; }
if LC_ALL=C grep -q -a -e "SOTNTST" -e "== TRAPACAS ==" -e "estagio.txt" "$ELF_TESTE"; then
    echo "ERRO: ps2/teste/sotn.elf é de um build de teste: rode sem --sem-compilar"
    exit 1
fi
# ELF de antes da V114 não acha o disco dentro da ISO (cdrom0:\DISK1.CUE;1)
if ! LC_ALL=C grep -q -a "DISK1.CUE;1" "$ELF_TESTE"; then
    echo "ERRO: ps2/teste/sotn.elf é antigo (não roda de dentro da ISO): rode sem --sem-compilar"
    exit 1
fi
"${PS2DEV:-$HOME/ps2dev/ps2dev}/ee/bin/mips64r5900el-ps2-elf-strip" -o "$TMPD/sotn.elf" "$ELF_TESTE"
VERSAO=$({ LC_ALL=C grep -a -o -E 'SOTN-PS2 V[0-9]+ \([0-9a-f]+\)\+?' "$TMPD/sotn.elf" || true; } |
         sed 's/^SOTN-PS2 //' | head -1)
VERSAO_CURTA="${VERSAO%% *}"
[[ "$VERSAO" == *+ ]] && VERSAO_CURTA+="+"
[ -n "$VERSAO_CURTA" ] || VERSAO_CURTA="sem-versao"

rm -rf "$SAIDA" && mkdir -p "$SAIDA"
node "$CRIADOR/criar.js" --config "$CFG" --elf "$TMPD/sotn.elf" --leia-me "$LEIA" --modo app --destino "$SAIDA"
python3 "$CRIADOR/montar_criador.py" --config "$CFG" --jogo-js "$AQUI/ps2/criador/jogo.js" \
    --elf "$TMPD/sotn.elf" --leia-me "$LEIA" --versao "$VERSAO_CURTA" \
    --saida "$SAIDA/Criar_CastlevaniaSOTN_PS2.html"
printf '%s\n' "${VERSAO:-sem versão}" > "$SAIDA/VERSAO.txt"
echo "versão: ${VERSAO:-sem versão}"
echo "pacote em: $SAIDA"

if [ "$ISO" = 1 ]; then
    F1="$ROM/Castlevania - Symphony of the Night (USA) (Track 1).bin"
    F2="$ROM/Castlevania - Symphony of the Night (USA) (Track 2).bin"
    [ -f "$F1" ] && [ -f "$F2" ] || { echo "ERRO: faltam as faixas do disco em $ROM"; exit 1; }
    node "$CRIADOR/criar.js" --config "$CFG" --elf "$TMPD/sotn.elf" --modo iso \
        --destino "$RAIZ/ELF OU ISO TESTE" ${ISO_DATA:+--data "$ISO_DATA"} \
        --jogo-js "$AQUI/ps2/criador/jogo.js" "$F1" "$F2"
    echo "ISO de TESTE (tem o jogo: nunca no git nem no GitHub) em: $RAIZ/ELF OU ISO TESTE/CD/"
fi
