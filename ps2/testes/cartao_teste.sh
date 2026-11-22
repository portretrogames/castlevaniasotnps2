#!/usr/bin/env bash
# Confere o memory card do PS1 imitado (ps2/psyz_ps2/cartao_ps1.c) no PC.
set -euo pipefail
AQUI="$(cd "$(dirname "$0")/.." && pwd)"   # Codigo/ps2
gcc -O2 -Wall -o /tmp/cartao_teste "$AQUI/testes/cartao_teste.c" "$AQUI/psyz_ps2/cartao_ps1.c"
/tmp/cartao_teste
