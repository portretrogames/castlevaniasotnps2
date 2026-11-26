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
LOG_BUILD=$(mktemp /tmp/sotn_check_build.XXXXXX)

# as mesmas flags zeradas do ps2_pacote.sh (lista LIMPO de lá; flag nova entra
# nas duas): uma variável de teste esquecida no terminal não vira o build daqui
LIMPO=(env AUTO_START=0 PS2_SOFTWARE=0 FORCAR_IOP=0 LOG_IMEDIATO=0 SUJAR_RAM=0
       CHECA_ALINHAMENTO=0 SEM_XA=0 SEM_SOM=0 ESTAGIO= SAVE= LOG=0)

echo "=== 1. Build (sotn.elf normal) ==="
if ! "${LIMPO[@]}" bash ferramentas/ps2_compilar.sh > "$LOG_BUILD" 2>&1; then
    awk '/ error|ERRO|FAILED/ { print; if (++n == 20) exit }' "$LOG_BUILD"
    tail -20 "$LOG_BUILD"
    echo "❌ build falhou (log completo em $LOG_BUILD)"
    exit 1
fi
AVISOS=$(awk '/warning:/ && !/stringop-/ { n++ } END { print n + 0 }' "$LOG_BUILD")
echo "✅ build ok: ps2/teste/sotn.elf ($(wc -c < ps2/teste/sotn.elf) bytes), avisos do gcc: $AVISOS"
# awk em vez de grep | head: com pipefail, o head fechando o pipe derrubaria o script
if [ "$AVISOS" -gt 0 ]; then
    awk '/warning:/ && !/stringop-/ { print; if (++n == 15) exit }' "$LOG_BUILD"
fi
rm -f "$LOG_BUILD"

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
    LOG=$(ls "$PASTA_PCSX2"/*_"$ROTULO".txt 2>/dev/null | head -1 || true)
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
    # jogo vivo até o fim: a linha "quadro:" (a cada 2 s) tem de aparecer nos
    # últimos ~8 s; exceção ou travamento param o jogo e as linhas somem
    ULTIMO=$(awk '/quadro: total=/ { t = $2; sub(/\]/, "", t) } END { print t + 0 }' "$LOG")
    if ! awk -v u="$ULTIMO" -v s="$SEGUNDOS" 'BEGIN { exit !(s <= 10 || u >= s - 8) }'; then
        echo "🚨 o jogo parou: última linha de quadro em ${ULTIMO} s (de ${SEGUNDOS} s)"
        exit 1
    fi
    echo "✅ sem aviso do runtime; jogo desenhando até ${ULTIMO} s"
fi
