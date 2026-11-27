#!/usr/bin/env bash
# Teste dos chefes no PCSX2 com save de verdade: para cada "fase:save" monta o
# build ESTAGIO=fase SAVE=saves_teste/save AUTO_START=1 (roteiro com FORTE:
# HP 9999), roda 100 s com fotos e resume o log; grade de fotos em
# /tmp/grade_<fase>.png. Os saves ficam em ../saves_teste (fora do git).
# Ex.: bash ferramentas/ps2_chefes.sh bo6:14_richter_bo6.mcr rbo6:18_shaft_dracula_rbo6.mcr
# Depois rode o ps2_compilar.sh normal (este deixa o ELF de teste na pasta).
# Codigo/ pelo caminho absoluto do próprio script (sem caminho fixo: a pasta
# do projeto pode mudar; absoluto: o CDPATH do terminal não desvia o cd)
cd "$(dirname "$(readlink -f -- "$0")")/.." || exit 1
L="../ELF OU ISO TESTE/resultados_logs/pcsx2"
S=../saves_teste
[ -e ps2/teste/estagio.txt ] && { echo "ERRO: ps2/teste/estagio.txt passaria por cima do ESTAGIO= (apague ou renomeie)"; exit 1; }
# roteiro: HP 9999 e força 999, modo deus (invencível); espera a fase (~32 s), depois avança para a
# direita (a entrada das arenas é à esquerda) atacando (□) e pulando (X), e
# recua de vez em quando (chefes que passam por cima)
{
    printf 'FORTE\nDEUS\n1900 -\n'
    for c in $(seq 1 40); do
        printf '40 D\n8 Q\n12 -\n8 Q\n12 -\n10 DX\n20 D\n8 Q\n12 -\n'
        if [ $((c % 4)) -eq 0 ]; then printf '40 E\n8 Q\n12 -\n'; fi
    done
} > ps2/teste/roteiro.txt
trap 'rm -f ps2/teste/roteiro.txt' EXIT
for par in "$@"; do
  e=${par%%:*}; s=${par#*:}
  AUTO_START=1 SAVE=$S/$s ESTAGIO=$e bash ferramentas/ps2_compilar.sh > /tmp/ch_b_$e.txt 2>&1 || { echo "$e: build falhou"; continue; }
  FOTOS=6 bash ferramentas/ps2_pcsx2.sh 100 ch_$e > /tmp/ch_p_$e.txt 2>&1
  f=$(ls -t "$L"/*_ch_${e}.txt | head -1)
  echo "== $e ($s): $(grep -a -c 'rc:' "$f") avisos rc, $(grep -a -c 'CutsceneAddrToPc' "$f") erros de cena; $(grep -a -o 'teste: save [0-9]* aplicado.*' "$f" | head -1)"
  grep -a "rc:\|CutsceneAddrToPc\|overlaps\|xception" "$f" | head -3
  grep -a "LogQuadro" "$f" | tail -1 | grep -o "em2s=[0-9]* ([0-9.]*/s).*prims=[0-9]*/q"
  montage -geometry 400x225+2+2 -tile 4x "$L/"$(basename "${f%.txt}")_0*.png /tmp/grade_$e.png 2>/dev/null
done
