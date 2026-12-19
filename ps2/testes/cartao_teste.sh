#!/usr/bin/env bash
# Confere o memory card do PS1 imitado (kit/psyz/cartao_ps1.c, kit 0.34.0) no PC.
set -euo pipefail
AQUI="$(cd "$(dirname "$0")/.." && pwd)"   # Codigo/ps2
gcc -O2 -Wall -o /tmp/cartao_teste "$AQUI/testes/cartao_teste.c" "$AQUI/../kit/psyz/cartao_ps1.c"
/tmp/cartao_teste
