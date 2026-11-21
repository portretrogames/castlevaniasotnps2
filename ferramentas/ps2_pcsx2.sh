#!/usr/bin/env bash
# Roda o ps2/teste/sotn.elf no PCSX2 sem tela (Xvfb) e guarda o log.
# Adaptado de "tekken 3 ps2/Codigo/ps2/tools/rodar_pcsx2_linux.sh" (mesmo
# PCSX2 extraído em ~/work/squashfs-root, HostFs ligado em ~/.config/PCSX2).
# Uso: bash ferramentas/ps2_pcsx2.sh [segundos=60] [rótulo]
# Log: ELF OU ISO TESTE/resultados_logs/pcsx2/<data_hora>[_rótulo].txt
set -u
SEG="${1:-60}"
ROT="${2:-}"
AQUI="$(cd "$(dirname "$0")/.." && pwd)"            # Codigo/
RAIZ="$(cd "$AQUI/.." && pwd)"
ELF="$AQUI/ps2/teste/sotn.elf"
PCSX2_DIR="${PCSX2_DIR:-$HOME/work/squashfs-root}"
SAIDA="$RAIZ/ELF OU ISO TESTE/resultados_logs/pcsx2"
mkdir -p "$SAIDA"
LOG="$SAIDA/$(date +%Y-%m-%d_%H-%M-%S)${ROT:+_$ROT}.txt"
TELA="${LOG%.txt}.png"

[ -f "$ELF" ] || { echo "falta $ELF (rode ferramentas/ps2_compilar.sh)"; exit 1; }
[ -x "$PCSX2_DIR/usr/bin/pcsx2-qt" ] || { echo "PCSX2 não achado em $PCSX2_DIR"; exit 1; }
P=; XP=
limpar() {
    [ -n "$P" ] && kill "$P" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    P=; XP=
}
trap limpar EXIT
trap 'exit 130' INT    # Ctrl+C: sai (o EXIT limpa)
trap 'exit 143' TERM
export QT_QPA_PLATFORM=xcb
# Vulkan falha no Xvfb; sem ele o PCSX2 usa OpenGL (igual ao script do Tekken)
export VK_DRIVER_FILES=/nonexistent VK_ICD_FILENAMES=/nonexistent
DISP=":$((90 + RANDOM % 100))"
Xvfb "$DISP" -screen 0 1280x720x24 >/dev/null 2>&1 & XP=$!
sleep 2
export DISPLAY="$DISP"
"$PCSX2_DIR/usr/bin/pcsx2-qt" -earlyconsolelog -logfile "$LOG" -batch \
    -fastboot -- "$ELF" >/dev/null 2>&1 & P=$!
sleep "$SEG"
if ! kill -0 "$P" 2>/dev/null; then
    echo "log: $LOG"
    echo "ERRO: o PCSX2 fechou antes do fim (veja o log)"
    exit 1
fi
import -window root "$TELA" 2>/dev/null
kill "$P" 2>/dev/null; sleep 1; kill -9 "$P" 2>/dev/null   # dá tempo de gravar o log
kill "$XP" 2>/dev/null; P=; XP=
echo "log: $LOG"
[ -s "$LOG" ] || { echo "ERRO: log vazio"; exit 1; }
echo "=== saída do port ==="
grep -a -E "^\[[DIWE]\]|^ps2:" "$LOG" | head -60
echo "..."
grep -a -E "quadro:" "$LOG" | tail -10
