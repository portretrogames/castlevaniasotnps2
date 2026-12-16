#!/usr/bin/env bash
# Roda o ps2/teste/sotn.elf no PCSX2 sem tela (Xvfb) e guarda o log.
# Adaptado de "PORT RETROGAMES/PS2/Playstation 1/Tekken 3/Codigo/ps2/tools/rodar_pcsx2_linux.sh" (mesmo
# PCSX2 extraído em ~/work/squashfs-root, HostFs ligado em ~/.config/PCSX2).
# Uso: [FOTOS=n] [AUDIO=1] bash ferramentas/ps2_pcsx2.sh [segundos=60] [rótulo]
#   AUDIO=1: grava o som do PCSX2 em <log>.wav (saída Cubeb numa saída nula
#   própria do PulseAudio/PipeWire; sem AUDIO o som fica em "Null")
#   (build AUTO_START: um ps2/teste/roteiro.txt dita os botões; ver ps2_resto.c)
# Log: ELF OU ISO TESTE/resultados_logs/pcsx2/<data_hora>[_rótulo].txt
set -u
SEG="${1:-60}"
FOTOS="${FOTOS:-0}"
AUDIO="${AUDIO:-0}"
if [ "$FOTOS" != 0 ]; then
    [[ "$FOTOS" =~ ^[0-9]+$ && "$SEG" =~ ^[0-9]+$ ]] ||
        { echo "FOTOS e segundos precisam ser inteiros"; exit 1; }
    FOTOS=$((10#$FOTOS)); SEG=$((10#$SEG))
    command -v import >/dev/null || { echo "FOTOS precisa do ImageMagick (import)"; exit 1; }
fi
ROT="${2:-}"
AQUI="$(cd "$(dirname "$0")/.." && pwd)"            # Codigo/
RAIZ="$(cd "$AQUI/.." && pwd)"
ELF="${ELF:-$AQUI/ps2/teste/sotn.elf}"   # ELF=... roda outro (ex.: o comprimido)
PCSX2_DIR="${PCSX2_DIR:-$HOME/work/squashfs-root}"
SAIDA="$RAIZ/ELF OU ISO TESTE/resultados_logs/pcsx2"
mkdir -p "$SAIDA"
LOG="$SAIDA/$(date +%Y-%m-%d_%H-%M-%S)${ROT:+_$ROT}.txt"
TELA="${LOG%.txt}.png"

[ -f "$ELF" ] || { echo "falta $ELF (rode ferramentas/ps2_compilar.sh)"; exit 1; }
[ -x "$PCSX2_DIR/usr/bin/pcsx2-qt" ] || { echo "PCSX2 não achado em $PCSX2_DIR"; exit 1; }
P=; XP=; AP=; MOD=
limpar() {
    [ -n "$P" ] && kill "$P" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    [ -n "$AP" ] && kill "$AP" 2>/dev/null
    [ -n "$MOD" ] && pactl unload-module "$MOD" 2>/dev/null
    P=; XP=; AP=; MOD=
}
trap limpar EXIT
trap 'exit 130' INT    # Ctrl+C: sai (o EXIT limpa)
trap 'exit 143' TERM
# Config própria do PCSX2 (cópia da ~/.config/PCSX2, que o port do Tekken também
# usa), com o som em "Null": no Xvfb não há saída de áudio e o PCSX2 abria uma
# caixa de erro no meio da tela, tapando a imagem do jogo nas capturas.
CFG="$RAIZ/ELF OU ISO TESTE/pcsx2_config"
mkdir -p "$CFG/PCSX2/inis"
for d in "$HOME/.config/PCSX2"/*; do
    n=$(basename "$d")
    [ "$n" = inis ] || ln -sfn "$d" "$CFG/PCSX2/$n"
done
INI="$HOME/.config/PCSX2/inis/PCSX2.ini"
[ -r "$INI" ] || { echo "falta $INI (configure o PCSX2 uma vez)"; exit 1; }
for f in "$HOME/.config/PCSX2/inis"/*; do       # os outros .ini, como estão
    [ "$(basename "$f")" = PCSX2.ini ] || ln -sfn "$f" "$CFG/PCSX2/inis/$(basename "$f")"
done
# só o Backend da seção [SPU2/Output], qualquer que seja o valor; grava num
# temporário e troca no fim (falha no meio não deixa o .ini vazio)
# (CRLF tirado; sem a chave, ela é acrescentada na seção, ou a seção no fim)
TMP=$(mktemp "$CFG/PCSX2/inis/PCSX2.ini.XXXXXX") || exit 1
SAIDA_SOM=Null
[ "$AUDIO" = 1 ] && SAIDA_SOM=Cubeb
awk -v saida="$SAIDA_SOM" '{sub(/\r$/, "")}
     /^\[/ {if (sec=="[SPU2/Output]" && !feito) {print "Backend = " saida; feito=1}; sec=$0}
     sec=="[SPU2/Output]" && /^Backend *=/ {$0="Backend = " saida; feito=1}
     {print}
     END {if (!feito) {if (sec!="[SPU2/Output]") print "[SPU2/Output]"; print "Backend = " saida}}' \
    "$INI" > "$TMP" && mv "$TMP" "$CFG/PCSX2/inis/PCSX2.ini" ||
    { rm -f "$TMP"; echo "não montou a config do PCSX2"; exit 1; }
export XDG_CONFIG_HOME="$CFG"
export QT_QPA_PLATFORM=xcb
# Vulkan falha no Xvfb; sem ele o PCSX2 usa OpenGL (igual ao script do Tekken)
export VK_DRIVER_FILES=/nonexistent VK_ICD_FILENAMES=/nonexistent
DISP=":$((90 + RANDOM % 100))"
Xvfb "$DISP" -screen 0 1280x720x24 >/dev/null 2>&1 & XP=$!
sleep 2
export DISPLAY="$DISP"
if [ "$AUDIO" = 1 ]; then
    export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
    SINK="sotn_pcsx2_$$"
    MOD=$(pactl load-module module-null-sink sink_name="$SINK") ||
        { echo "AUDIO=1: sem PulseAudio/PipeWire (pactl)"; exit 1; }
    export PULSE_SINK="$SINK"
    command -v parec >/dev/null || { echo "AUDIO=1: falta o parec (pulseaudio-utils)"; exit 1; }
    parec -d "$SINK.monitor" --file-format=wav "${LOG%.txt}.wav" & AP=$!
fi
"$PCSX2_DIR/usr/bin/pcsx2-qt" -earlyconsolelog -logfile "$LOG" -batch \
    -fastboot -- "$ELF" >/dev/null 2>&1 & P=$!
if [ "$FOTOS" -gt 0 ]; then          # FOTOS=n: captura a cada n segundos
    t=0
    while [ $((t + FOTOS)) -lt "$SEG" ] && kill -0 "$P" 2>/dev/null; do
        sleep "$FOTOS"; t=$((t + FOTOS))
        import -window root "${LOG%.txt}_$(printf %04d "$t")s.png" ||
            echo "aviso: captura de ${t}s falhou"
    done
    kill -0 "$P" 2>/dev/null && sleep $((SEG - t))
else
    sleep "$SEG"
fi
if ! kill -0 "$P" 2>/dev/null; then
    echo "log: $LOG"
    echo "ERRO: o PCSX2 fechou antes do fim (veja o log)"
    exit 1
fi
import -window root "$TELA" 2>/dev/null
kill "$P" 2>/dev/null; sleep 1; kill -9 "$P" 2>/dev/null   # dá tempo de gravar o log
kill "$XP" 2>/dev/null; P=; XP=
if [ -n "$AP" ]; then
    kill "$AP" 2>/dev/null; wait "$AP" 2>/dev/null; AP=
    pactl unload-module "$MOD" 2>/dev/null; MOD=
    # só o cabeçalho (44 bytes) = a gravação não pegou nada
    if [ "$(stat -c %s "${LOG%.txt}.wav" 2>/dev/null || echo 0)" -gt 1024 ]; then
        echo "som: ${LOG%.txt}.wav"
    else
        echo "ERRO: AUDIO=1 não gravou som (${LOG%.txt}.wav vazio)"
        AUDIO_FALHOU=1
    fi
fi
echo "log: $LOG"
[ -s "$LOG" ] || { echo "ERRO: log vazio"; exit 1; }
echo "=== saída do port ==="
grep -a -E "^\[[DIWE]\]|^ps2:" "$LOG" | head -60
echo "..."
grep -a -E "quadro:" "$LOG" | tail -10
[ "${AUDIO_FALHOU:-0}" = 1 ] && exit 1
exit 0
