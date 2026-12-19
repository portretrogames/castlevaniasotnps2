#!/usr/bin/env bash
# Confere o leitor de ISO do port (kit/psyz/ps2_iso.c, kit 0.34.0) no PC: os 296
# arquivos lidos de dentro do .bin têm que ser iguais aos extraídos em disks/us.
set -euo pipefail
AQUI="$(cd "$(dirname "$0")/../.." && pwd)"   # Codigo/
D="$AQUI/referencia/sotn-decomp/disks"
gcc -O2 -Wall -I"$AQUI/kit/psyz" -I"$AQUI/ps2/psyz_ps2" -o /tmp/iso_teste "$AQUI/ps2/testes/iso_teste.c"
(cd "$D/us" && find . -type f | sed 's|^\./||' | sort) | /tmp/iso_teste "$D/sotn.us.cue" "$D/us"
