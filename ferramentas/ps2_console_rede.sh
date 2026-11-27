#!/usr/bin/env bash
# Roda o ps2/teste/sotn.elf no PS2 DE VERDADE da bancada (ps2bot + PS2LINK pela
# rede) e grava log, vídeo e som da placa de captura.
#
# Uso: bash ferramentas/ps2_console_rede.sh [segundos=100] [rótulo]
#   Antes: compile (ex.: AUTO_START=1 ESTAGIO=st0 bash ferramentas/ps2_compilar.sh) e,
#   no build AUTO_START, o roteiro em ps2/teste/roteiro.txt (botões automáticos).
#   Botões à mão durante o teste: ps2ctl press X (em outro terminal; não use o
#   ps2tela durante a gravação, a captura fica ocupada).
#
# Saída: ELF OU ISO TESTE/resultados_logs/console_rede/<data_hora>[_rótulo].txt
#        (log do port pela rede) e .mkv (vídeo + som da UGREEN).
#
# Rodando de host: o port NÃO reinicia o IOP (o PS2LINK continua vivo) e lê o
# disco pela REDE (ps2/teste/disks): o tempo de leitura não é o do pendrive.
# No fim (também com Ctrl+C) solta os botões e reseta o PS2 pelo botão
# (ps2ctl reset), esperando o PS2LINK voltar.
set -u
SEG="${1:-100}"
ROT="${2:-}"
[[ "$SEG" =~ ^[0-9]+$ ]] && [ "$SEG" -gt 0 ] || { echo "segundos: inteiro maior que 0"; exit 2; }
ROT="${ROT//[^A-Za-z0-9_.-]/_}"
AQUI="$(cd "$(dirname "$0")/.." && pwd)"   # Codigo/
RAIZ="$(cd "$AQUI/.." && pwd)"
ELF="$AQUI/ps2/teste/sotn.elf"
IP="${PS2HOSTNAME:-$(tr -d '[:space:]' < "$HOME/.ps2_ip" 2>/dev/null)}"
IP="${IP:-192.168.18.250}"
PS2CLIENT="${PS2CLIENT:-$(command -v ps2client || echo "$HOME/ps2dev/ps2dev/bin/ps2client")}"
SAIDA="$RAIZ/ELF OU ISO TESTE/resultados_logs/console_rede"
VIDEO="${PS2_VIDEO:-/dev/video0}"
AUDIO="${PS2_AUDIO:-hw:CARD=U15390,DEV=0}"

[ -f "$ELF" ] || { echo "falta $ELF (rode ferramentas/ps2_compilar.sh)"; exit 1; }
command -v ps2ctl >/dev/null || { echo "falta o ps2ctl (~/"PROJETOS/PORT RETROGAMES/PS2/AUTOMAÇÃO PS2/instalar.sh")"; exit 1; }
[ -x "$PS2CLIENT" ] || { echo "falta o ps2client ($PS2CLIENT)"; exit 1; }
command -v ffmpeg >/dev/null || { echo "falta o ffmpeg"; exit 1; }

# Uma execução por vez: PS2, ps2bot e captura são um só e a bancada é usada
# pelos outros ports também (Tekken, Mario...). Trava comum da bancada e, por
# garantia, nenhum ps2client de outro projeto rodando (22/11: um teste daqui
# resetou o PS2 no meio de um teste do Tekken).
exec 9>/tmp/ps2_bancada.lock
flock -n 9 || { echo "a bancada do PS2 está em uso (trava /tmp/ps2_bancada.lock)"; exit 1; }
if pgrep -x ps2client >/dev/null; then
    echo "a bancada do PS2 está em uso por outro projeto (ps2client rodando):"
    pgrep -a -x ps2client
    exit 1
fi

mkdir -p "$SAIDA"
BASE="$SAIDA/$(date +%Y-%m-%d_%H-%M-%S)${ROT:+_$ROT}"

responde() { ping -c1 -W1 "$IP" >/dev/null 2>&1; }
# espera o PS2LINK responder, por até $1 segundos (tempo de relógio)
esperar_ps2link() {
    local fim=$((SECONDS + ${1:-60}))
    while [ "$SECONDS" -lt "$fim" ]; do
        responde && { sleep 3; return 0; }   # +3 s para o PS2LINK abrir a porta
        sleep 1
    done
    return 1
}
# depois do reset: o jogo rodando de host: mantém a rede do PS2LINK viva, então
# primeiro espera ela CAIR (o PS2 reiniciou) e depois voltar
esperar_reinicio() {
    local fim=$((SECONDS + 15))
    while [ "$SECONDS" -lt "$fim" ] && responde; do sleep 0.5; done
    esperar_ps2link 60
}

GRAV=
LANCOU=0
parar_gravacao() {
    [ -n "$GRAV" ] || return 0
    kill -INT "$GRAV" 2>/dev/null
    for _ in 1 2 3 4 5 6 7 8 9 10; do
        kill -0 "$GRAV" 2>/dev/null || break
        sleep 0.5
    done
    kill -KILL "$GRAV" 2>/dev/null
    wait "$GRAV" 2>/dev/null
    GRAV=
}
voltar_ps2link() {
    ps2ctl clear >/dev/null 2>&1
    if [ "$LANCOU" = 1 ]; then
        LANCOU=0
        echo "==> Resetando o PS2 (volta ao PS2LINK)"
        ps2ctl reset >/dev/null || echo "AVISO: ps2ctl reset falhou"
        esperar_reinicio || echo "AVISO: o PS2LINK não voltou depois do reset"
    fi
}
trap 'parar_gravacao; voltar_ps2link' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# PS2 ligado e no PS2LINK? Se não responde: liga (ou reseta, se já estava ligado)
if ! responde; then
    echo "==> PS2 não responde: ligando pelo ps2bot"
    ps2ctl power >/dev/null
    esperar_ps2link 60 || { ps2ctl reset >/dev/null; esperar_ps2link 60; } ||
        { echo "ERRO: o PS2LINK ($IP) não respondeu"; exit 1; }
fi
ps2ctl clear >/dev/null

echo "==> Gravando vídeo e som: $BASE.mkv"
ffmpeg -loglevel error -y -f v4l2 -input_format mjpeg -video_size 1280x720 -i "$VIDEO" \
    -f alsa -i "$AUDIO" -c:v copy -c:a pcm_s16le "$BASE.mkv" </dev/null &
GRAV=$!
sleep 2
kill -0 "$GRAV" 2>/dev/null || { GRAV=; echo "ERRO: a captura não abriu ($VIDEO / $AUDIO)"; exit 1; }

echo "==> Rodando $(basename "$ELF") no PS2 ($IP) por $SEG s; log: $BASE.txt"
cd "$AQUI/ps2/teste" || exit 1          # host: = esta pasta
LANCOU=1
INICIO=$SECONDS
timeout -k 5 "$SEG" "$PS2CLIENT" -h "$IP" execee "host:$(basename "$ELF")" > "$BASE.txt" 2>&1
RC=$?
# ps2client que falhou antes de mandar o ELF (porta ocupada, sem rede): nada
# rodou no PS2, não reseta. Qualquer outra saída: reseta (pode ter rodado).
if [ "$RC" != 124 ] && [ $((SECONDS - INICIO)) -lt 5 ] &&
   grep -q -E "^Error: Could not|Connection refused|No route" "$BASE.txt"; then
    LANCOU=0
fi
parar_gravacao
voltar_ps2link

echo "log: $BASE.txt"
[ -s "$BASE.mkv" ] && echo "vídeo: $BASE.mkv" || echo "AVISO: vídeo vazio"
grep -a -E "^ps2:|som:|xa:" "$BASE.txt" | head -20
echo "..."
grep -a "quadro:" "$BASE.txt" | sed 's/.*quadro: //' | tail -6
# 124 = acabou o tempo (o normal: o jogo não termina sozinho)
if [ "$RC" != 124 ] && [ "$RC" != 0 ]; then
    echo "ERRO: ps2client saiu com $RC (ver o log)"
    exit "$RC"
fi
