#!/usr/bin/env bash
# Bancada (boot no wLE): copia um arquivo do PC para mass:/APPS/SOTN/ do
# pendrive (substitui o de mesmo nome) e, com RODAR=1, roda o ELF copiado e
# tira fotos da tela. Não use com outra bancada rodando (Tekken etc.).
# Uso: bash ferramentas/bancada_wle/enviar.sh <arquivo> [RODAR=1]
set -u
AQUI="$(cd "$(dirname "$0")" && pwd)"
source "$AQUI/comum.sh"
ARQ="$(readlink -f "$1")"
[ -f "$ARQ" ] || { echo "falta $1"; exit 1; }
exec 9>/tmp/ps2_bancada.lock
flock -n 9 || { echo "a bancada está em uso"; exit 1; }
pgrep -x ps2client >/dev/null && { echo "há um ps2client rodando (outra bancada?)"; exit 1; }
ps2client_wle_preparar || exit 1
# pasta só com o arquivo: o host:/ lista o primeiro item logo abaixo de ../
PASTA="$(mktemp -d /tmp/bancada_envio.XXXX)"
cp "$ARQ" "$PASTA/"
host_abrir "$PASTA"
ps2tela /tmp/bancada_envio_1.jpg >/dev/null
P DOWN 0.4; P R1 1; P CIRCLE 1                     # Copy
P TRIANGLE 1.5; ir_para_sotn
P R1 1
listen_novo "$PASTA"                               # conexão nova para a leitura
P CIRCLE 3                                          # Paste
# espera a cópia (~400 KB/s): tamanho / 300 KB + folga
TAM=$(stat -c%s "$ARQ"); sleep $(( TAM / 300000 + 10 ))
ps2tela /tmp/bancada_envio_2.jpg >/dev/null
listen_parar
rm -rf "$PASTA"
echo "copiado (veja /tmp/bancada_envio_2.jpg)"
if [ "${2:-}" = "RODAR=1" ]; then
    NOME="$(basename "$ARQ")"
    case "$NOME" in
        sotn.elf) N=4 ;; sotn_log.elf) N=5 ;; *) echo "só sotn.elf/sotn_log.elf rodam"; exit 0 ;;
    esac
    P TRIANGLE 1; P CIRCLE 2                         # recarrega a pasta (cursor no topo)
    for i in $(seq 1 $N); do P DOWN; done
    P CIRCLE 0.1
    fotos 12 3 /tmp/bancada_grade.jpg
    echo "fotos em /tmp/bancada_grade.jpg (uma a cada 3 s)"
fi
