#!/usr/bin/env bash
# Verificação rápida do port do SOTN (rodar dentro de Codigo/):
#   ./check.sh       compila o sotn.elf normal e confere o git
#   ./check.sh 30    também roda 30 s no PCSX2 e procura erros do jogo no log
# Limite: o PCSX2 perdoa erros que travam o console (acesso desalinhado, endereço
# fora da RAM...). O que for de fase/chefe/hardware se confirma na bancada.
set -euo pipefail

SEGUNDOS="${1:-0}"
LOG_BUILD=/tmp/sotn_check_build.log
PASTA_PCSX2="../ELF OU ISO TESTE/resultados_logs/pcsx2"

[ -f ferramentas/ps2_compilar.sh ] || { echo "ERRO: rode dentro de Codigo/"; exit 1; }
case "$SEGUNDOS" in *[!0-9]*) echo "uso: $0 [segundos]"; exit 1 ;; esac

# mesmas flags zeradas do ps2_pacote.sh: uma variável de teste esquecida no
# terminal (AUTO_START, SAVE...) não pode virar o build conferido aqui
LIMPO=(env AUTO_START=0 PS2_SOFTWARE=0 FORCAR_IOP=0 LOG_IMEDIATO=0 SUJAR_RAM=0
       CHECA_ALINHAMENTO=0 SEM_XA=0 SEM_SOM=0 ESTAGIO= SAVE= LOG=0)

echo "=== 1. Build (sotn.elf normal) ==="
if ! "${LIMPO[@]}" bash ferramentas/ps2_compilar.sh > "$LOG_BUILD" 2>&1; then
    grep -E " error|ERRO|FAILED" "$LOG_BUILD" | head -20 || true
    tail -20 "$LOG_BUILD"
    echo "❌ build falhou (log completo em $LOG_BUILD)"
    exit 1
fi
AVISOS=$(grep "warning:" "$LOG_BUILD" | grep -vc "stringop-" || true)
echo "✅ build ok: ps2/teste/sotn.elf ($(wc -c < ps2/teste/sotn.elf) bytes), avisos do gcc: $AVISOS"
[ "$AVISOS" -gt 0 ] && grep "warning:" "$LOG_BUILD" | grep -v "stringop-" | head -15

echo "=== 2. Git ==="
# arquivos do jogo/binários que o .gitignore deixou passar (aspas: nomes com acento)
PROIBIDOS=$(git status --porcelain | sed 's/"$//' |
    grep -Ei '\.(elf|bin|cue|iso|ppf|mcr|str|xa)$|(^|/)(ROM|disks|saves_teste)/|SLUS_|DRA\.BIN' || true)
if [ -n "$PROIBIDOS" ]; then
    echo "🚨 arquivo do jogo ou binário no git status:"
    echo "$PROIBIDOS"
    exit 1
fi
echo "✅ nada do jogo no git status"

if [ "$SEGUNDOS" -gt 0 ]; then
    echo "=== 3. PCSX2 (${SEGUNDOS} s) ==="
    bash ferramentas/ps2_pcsx2.sh "$SEGUNDOS" check
    LOG=$(ls -t "$PASTA_PCSX2"/*check*.txt 2>/dev/null | head -1 || true)
    [ -n "$LOG" ] || { echo "❌ log do PCSX2 não encontrado em $PASTA_PCSX2"; exit 1; }
    echo "log: $LOG"
    # só o que o jogo escreve: exceção do EE (ps2_excecao.c) e avisos do runtime
    # do código recompilado ("rc: ..."). Palavras soltas como TLB/EPC aparecem no
    # log do próprio PCSX2 e dariam alarme falso.
    ERROS=$(grep -E "ps2: EXCECAO|(^|[] ])rc: " "$LOG" || true)
    if [ -n "$ERROS" ]; then
        echo "🚨 erro do jogo no log:"
        echo "$ERROS" | head -15
        exit 1
    fi
    echo "✅ sem exceção nem aviso do runtime"
fi
