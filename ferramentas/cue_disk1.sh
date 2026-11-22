#!/usr/bin/env bash
# Escreve na saída o .cue dado com os arquivos renomeados para o padrão dos
# ports: 1º FILE -> disk1.bin, 2º -> disk1_2.bin, 3º -> disk1_3.bin...
# Uso: bash ferramentas/cue_disk1.sh original.cue > disk1.cue
set -eu
awk 'BEGIN { n = 0 }
     /^[ \t]*FILE[ \t]/ {
         n++
         nome = (n == 1) ? "disk1.bin" : "disk1_" n ".bin"
         sub(/"[^"]*"/, "\"" nome "\"")
     }
     { sub(/\r$/, ""); print }
     END { if (n == 0) { print "cue_disk1.sh: nenhuma linha FILE \"...\"" > "/dev/stderr"; exit 1 } }' "$1"
