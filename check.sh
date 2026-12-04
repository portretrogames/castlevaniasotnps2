#!/usr/bin/env bash
# Verificação rápida do port do SOTN (rodar dentro de Codigo/):
#   ./check.sh       compila o sotn.elf normal e confere o git
#   ./check.sh 30    também roda esse sotn.elf 30 s no PCSX2 e confere o log
# Limite: o PCSX2 perdoa erros que travam o console (acesso desalinhado, endereço
# fora da RAM...), e o tratador de exceção (ps2_excecao.c) só existe no
# sotn_log.elf com log no pendrive. O que for de fase/chefe/hardware se confirma
# na bancada.
set -euo pipefail

SEGUNDOS="${1:-0}"
PASTA_PCSX2="../ELF OU ISO TESTE/resultados_logs/pcsx2"

[ -f ferramentas/ps2_compilar.sh ] || { echo "ERRO: rode dentro de Codigo/"; exit 1; }
case "$SEGUNDOS" in *[!0-9]*|"") echo "uso: $0 [segundos]"; exit 1 ;; esac
# PCSX2: menos de 20 s não chega a mostrar quadros do jogo (boot ~10 s)
if [ "$SEGUNDOS" -gt 0 ] && [ "$SEGUNDOS" -lt 20 ]; then
    echo "uso: $0 [segundos]  (PCSX2: 20 s ou mais)"; exit 1
fi
LOG_BUILD=$(mktemp /tmp/sotn_check_build.XXXXXX)

# as mesmas flags zeradas dos empacotadores (OPCOES_TESTE do comum_pacote.sh,
# que também recusa uma opção nova do ps2_compilar.sh fora da lista): uma
# variável de teste esquecida no terminal não vira o build daqui
AQUI="$(pwd)"
# shellcheck source=ferramentas/comum_pacote.sh
source ferramentas/comum_pacote.sh
conferir_opcoes || exit 1

echo "=== 1. Build (sotn.elf normal) ==="
if ! env "${OPCOES_TESTE[@]}" LOG=0 bash ferramentas/ps2_compilar.sh > "$LOG_BUILD" 2>&1; then
    awk '/ error|ERRO|FAILED/ { print; if (++n == 20) exit }' "$LOG_BUILD"
    tail -20 "$LOG_BUILD"
    echo "❌ build falhou (log completo em $LOG_BUILD)"
    exit 1
fi
if elf_de_teste ps2/teste/sotn.elf; then
    echo "❌ o sotn.elf saiu com a marca de build de teste (opção de teste ligada no build normal?)"
    exit 1
fi
AVISOS=$(awk '/warning:/ && !/stringop-/ { n++ } END { print n + 0 }' "$LOG_BUILD")
echo "✅ build ok: ps2/teste/sotn.elf ($(wc -c < ps2/teste/sotn.elf) bytes), avisos do gcc: $AVISOS"
# awk em vez de grep | head: com pipefail, o head fechando o pipe derrubaria o script
if [ "$AVISOS" -gt 0 ]; then
    awk '/warning:/ && !/stringop-/ { print; if (++n == 15) exit }' "$LOG_BUILD"
fi
rm -f "$LOG_BUILD"

echo "=== 1b. Kit (cópia do ps2-port-kit, sem ps1/) ==="
# kit/ é cópia da base PORT RETROGAMES/PS2/ps2-port-kit (kit/ORIGEM.txt): corrigir
# lá e sincronizar com --sem-ps1, nunca aqui. A camada ps1/ (PolyForm NC) não
# entra neste port (AGPL). Sem a base (clone do GitHub), só mostra a origem.
BASE_KIT="../../../ps2-port-kit"
if [ -x "$BASE_KIT/ferramentas/sincronizar.sh" ]; then
    "$BASE_KIT/ferramentas/sincronizar.sh" --conferir --sem-ps1 --sem-snes kit || { echo "❌ kit/ diferente da base"; exit 1; }
else
    echo "ℹ️  base ps2-port-kit não encontrada; kit/: $(head -1 kit/ORIGEM.txt 2>/dev/null)"
fi

echo "=== 2. Git ==="
# -uall: arquivo dentro de pasta nova aparece com o caminho (senão só "?? pasta/");
# cut tira o prefixo de status ("?? "); quotepath=false: acentos sem aspas
STATUS=$(git -c core.quotepath=false status --porcelain -uall) ||
    { echo "❌ git status falhou"; exit 1; }
PROIBIDOS=$(printf '%s\n' "$STATUS" | cut -c4- |
    grep -Ei '\.(elf|bin|cue|iso|ppf|mcr|str|xa)$|(^|/)(ROM|disks|saves_teste|build)/|SLUS_|DRA\.BIN' || true)
if [ -n "$PROIBIDOS" ]; then
    echo "🚨 arquivo do jogo ou binário no git status:"
    echo "$PROIBIDOS"
    exit 1
fi
echo "✅ nada do jogo no git status"

if [ "$SEGUNDOS" -gt 0 ]; then
    echo "=== 3. PCSX2 (${SEGUNDOS} s) ==="
    ROTULO="check_$$_$(date +%s)"   # único: não confunde com log de outra rodada
    ELF="$PWD/ps2/teste/sotn.elf" bash ferramentas/ps2_pcsx2.sh "$SEGUNDOS" "$ROTULO"
    LOG=
    for f in "$PASTA_PCSX2"/*_"$ROTULO".txt; do [ -e "$f" ] && { LOG="$f"; break; }; done
    [ -n "$LOG" ] || { echo "❌ log do PCSX2 não encontrado ($ROTULO)"; exit 1; }
    echo "log: $LOG"
    # avisos do runtime do código recompilado ("rc: ..."). Palavras soltas como
    # TLB/EPC aparecem no log do próprio PCSX2 e dariam alarme falso.
    ERROS=$(grep -E '(^|\]|[[:space:]])rc: ' "$LOG" || true)
    if [ -n "$ERROS" ]; then
        echo "🚨 aviso do runtime no log:"
        printf '%s\n' "$ERROS" | awk 'NR <= 15'
        exit 1
    fi
    # jogo vivo até o fim: a linha "quadro:" (a cada 2 s, no VSync) tem de
    # aparecer nos últimos ~8 s com quadros desenhados (em2s > 0); travado, ela
    # some ou continua com em2s=0. O tempo sai de dentro do [ ... ] do começo.
    read -r ULTIMO EM2S < <(awk '/quadro: total=/ && match($0, /\[[[:space:]]*[0-9]+(\.[0-9]+)?\]/) {
            t = substr($0, RSTART + 1, RLENGTH - 2); gsub(/[[:space:]]/, "", t)
            e = $0; sub(/.*em2s=/, "", e); sub(/[^0-9].*/, "", e)
        } END { print t + 0, e + 0 }' "$LOG")
    if ! awk -v u="$ULTIMO" -v e="$EM2S" -v s="$SEGUNDOS" 'BEGIN { exit !(u >= s - 8 && e > 0) }'; then
        echo "🚨 o jogo parou: última linha de quadro em ${ULTIMO} s (de ${SEGUNDOS} s), em2s=${EM2S}"
        exit 1
    fi
    echo "✅ sem aviso do runtime; jogo desenhando até ${ULTIMO} s (${EM2S} quadros nos últimos 2 s)"
fi
