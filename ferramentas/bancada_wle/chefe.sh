#!/usr/bin/env bash
# Bancada: um chefe no console com o build de teste já no pendrive. Escreve o
# estagio.txt (fase + save), copia para mass:/APPS/SOTN/, roda o sotn.elf e
# tira fotos (/tmp/bancada_grade.jpg).
#
# Uso: [FOTOS=n] bash ferramentas/bancada_wle/chefe.sh <fase> <save.mcr>
#   ex.: bash ferramentas/bancada_wle/chefe.sh rbo6 18_shaft_dracula_rbo6.mcr
#
# Antes, uma vez por build de teste (no pendrive, com enviar.sh):
#   - o build: LOG=1 AUTO_START=1 bash ferramentas/ps2_compilar.sh, comprimido
#     (kit/ferramentas/comprimir_elf.sh) como sotn.elf + o sotn_dados.elf dele;
#   - roteiro.txt com FORTE e DEUS (o do ps2_chefes.sh serve);
#   - os saves (../saves_teste/*.mcr) que forem usados.
# O build normal (pacote) ignora estagio.txt, roteiro.txt e os .mcr.
set -u
[ $# = 2 ] || { echo "uso: $0 <fase> <save.mcr>"; exit 1; }
# os mesmos nomes que o jogo aceita (ps2_main.c, NomeOk): erro aqui, não
# depois de minutos de cópia e fotos
[[ "$1" =~ ^[A-Za-z0-9_-]+$ && ${#1} -lt 32 ]] || { echo "fase inválida: $1"; exit 1; }
S="${2##*/}"
[[ "$S" =~ ^[A-Za-z0-9_-][A-Za-z0-9._-]*$ && ${#S} -lt 64 ]] || { echo "save inválido: $S"; exit 1; }
AQUI="$(cd "$(dirname "$0")" && pwd)"
D="$(mktemp -d /tmp/chefe.XXXX)" || exit 1
trap 'rm -rf "$D"' EXIT
printf '# escrito por chefe.sh\n%s\nSAVE %s\n' "$1" "$S" > "$D/estagio.txt" || exit 1
FOTOS="${FOTOS:-50}" RODAR_ELF=sotn.elf bash "$AQUI/enviar.sh" "$D/estagio.txt" RODAR=1
