#!/usr/bin/env bash
# Confere o leitor de ISO do port (ps2/psyz_ps2/ps2_iso.c) no PC: os 296
# arquivos lidos de dentro do .bin têm que ser iguais aos extraídos em disks/us.
set -euo pipefail
AQUI="$(cd "$(dirname "$0")/../.." && pwd)"   # Codigo/
D="$AQUI/referencia/sotn-decomp/disks"
gcc -O2 -Wall -o /tmp/iso_teste "$AQUI/ps2/testes/iso_teste.c"
(cd "$D/us" && find . -type f | sed 's|^\./||' | sort) | /tmp/iso_teste "$D/sotn.us.cue" "$D/us"
