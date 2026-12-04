#!/usr/bin/env bash
# Teste do SOTN na bancada num modo de vídeo padrão do kit 0.17.0 (kit/teste_video.h).
#
# Os quatro modos, com a tabela no fim (decisão do Guilherme para todos os ports):
#   kit/ferramentas/bancada/matriz_video.sh -- bash ferramentas/bancada_video.sh
# Um modo só:
#   KIT_TESTE_VIDEO=1 KIT_TESTE_VIDEO_NOME=480p169 bash ferramentas/bancada_video.sh
#
# Compila o sotn_log.elf no modo (só ps2_tela.c e ps2_main.c recompilam), entra direto numa área
# (ESTAGIO, padrão nz0: o Alucard andando, com o castelo desenhado) e roda no PS2 da bancada.
# Resultado em ps2/teste/bancada_video/<modo>/: compilar.txt, rgforge.txt, tela.png (no 240p a foto
# não vale) e tela.log (o log do jogo, que o rgforge traz pelo host:). Passa se o log diz o modo certo, os últimos quadros ficam a 59/s ou mais e não há
# exceção; nos modos com foto, também a foto (TELA: PASSA do rgforge).
# 240p (KIT_SEM_FOTO=1): a captura UGREEN não sincroniza 240p, então vale só o log. Depois do 240p a
# captura fica sem imagem (04/12: os modos seguintes deram tela preta já antes do ELF, na tela do
# PS2LINK): antes de cada foto a placa é recomeçada (ps2tela --parar; usbreset 345f:2131).
# SO_CONFERIR=1: só confere de novo o que já está na pasta do modo (sem compilar nem rodar).
set -uo pipefail
AQUI="$(cd "$(dirname "$0")/.." && pwd)"
: "${KIT_TESTE_VIDEO:?use KIT_TESTE_VIDEO=0..3 (ou rode pelo kit/ferramentas/bancada/matriz_video.sh)}"
# o nome que o ELF escreve no log (kit_teste_video_nome); a pasta usa o do matriz_video.sh, se vier
NOMES=(480p43 480p169 240p43 480i43)
[[ "$KIT_TESTE_VIDEO" =~ ^[0-3]$ ]] || { echo "KIT_TESTE_VIDEO=$KIT_TESTE_VIDEO: use 0..3"; exit 2; }
MODO="${NOMES[$KIT_TESTE_VIDEO]}"
NOME="${KIT_TESTE_VIDEO_NOME:-$MODO}"
D="$AQUI/ps2/teste/bancada_video/$NOME"
mkdir -p "$D"
r=0
if [ "${SO_CONFERIR:-0}" = 1 ]; then
    grep -aq "^TELA: PASSA" "$D/rgforge.txt" 2>/dev/null || r=1
else
rm -f "$D"/tela.png "$D"/tela.log "$D"/tela_antes.jpg

if ! LOG=1 ESTAGIO="${ESTAGIO:-nz0}" KIT_TESTE_VIDEO="$KIT_TESTE_VIDEO" \
        bash "$AQUI/ferramentas/ps2_compilar.sh" > "$D/compilar.txt" 2>&1; then
    tail -15 "$D/compilar.txt"
    echo "$NOME: ERRO na compilação (ver $D/compilar.txt)"
    exit 2
fi

# a captura volta do 240p (ou de outra troca de modo) sem sinal: recomeça a placa antes da foto,
# com a trava da bancada (revisão: não derrubar a captura de outro teste que esteja rodando)
if [ "${KIT_SEM_FOTO:-0}" != 1 ] && command -v usbreset >/dev/null; then
    flock -w "${ESPERA:-1800}" /tmp/ps2_bancada.lock sh -c \
        'ps2tela --parar 2>/dev/null; usbreset 345f:2131 >/dev/null 2>&1 || echo "aviso: usbreset da captura falhou"; sleep 3' ||
        echo "aviso: bancada ocupada, captura não recomeçada"
fi
rgforge console "$AQUI/ps2/teste/sotn_log.elf" --pasta --seg "${SEG:-60}" --saida "$D/tela.png" |
    tee "$D/rgforge.txt" | tail -3
r=${PIPESTATUS[0]}
fi
LOGJ="$D/tela.log"
[ -f "$LOGJ" ] || { echo "$NOME: FALHA — sem o log do jogo ($LOGJ)"; exit 1; }

falha=()
grep -aq "modo de teste $MODO (" "$LOGJ" || falha+=("o log não diz 'modo de teste $MODO'")
# a linha do tratador do sotn_log.elf (ps2_excecao.c) e os erros do port
if grep -aqE "ps2: EXCECAO|ps2: ERRO|EXCEPTION" "$LOGJ"; then
    falha+=("exceção ou erro no log: $(grep -aE "ps2: EXCECAO|ps2: ERRO|EXCEPTION" "$LOGJ" | head -1 | cut -c1-120)")
fi
# relatórios de quadro (a cada 2 s): pelo menos 10 (o jogo andou uns 20 s, não parou logo depois
# do primeiro) e os 5 últimos a 59/s ou mais
nrel=$(grep -acE "em2s=[0-9]+ \([0-9.]+/s\)" "$LOGJ")
ult=$(grep -aoE "em2s=[0-9]+ \(([0-9.]+)/s\)" "$LOGJ" | tail -5 | sed -E 's/.*\(([0-9.]+)\/s\)/\1/')
if [ "$nrel" -lt 10 ]; then
    falha+=("só $nrel relatórios de quadro no log (o jogo parou?)")
elif echo "$ult" | awk '$1 < 59 { ruim = 1 } END { exit !ruim }'; then
    falha+=("quadros/s abaixo de 59: $(echo $ult)")
fi
if [ "${KIT_SEM_FOTO:-0}" != 1 ] && [ "$r" != 0 ]; then
    falha+=("foto: $(grep -a "^TELA:" "$D/rgforge.txt" | tail -1)")
    if [ -f "$D/tela_antes.jpg" ] && python3 -c "
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('L').resize((64, 36))
sys.exit(0 if max(im.getextrema()) < 40 else 1)" "$D/tela_antes.jpg" 2>/dev/null; then
        falha+=("a foto de ANTES do ELF já estava preta: captura sem sinal (rode este modo de novo)")
    fi
fi
[ "$r" = 3 ] && falha+=("o PS2 não desligou")

echo "$NOME: quadros/s $(echo $ult) | $(grep -a "ps2: tela: GS" "$LOGJ" | head -1 | sed 's/.*ps2: tela: //')"
if [ "${#falha[@]}" -gt 0 ]; then
    echo "$NOME: FALHA"
    printf '  - %s\n' "${falha[@]}"
    exit 1
fi
echo "$NOME: PASSA"
