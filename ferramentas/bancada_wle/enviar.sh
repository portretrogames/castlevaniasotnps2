#!/usr/bin/env bash
# Bancada (boot no wLE): copia um arquivo do PC para mass:/APPS/SOTN/ do
# pendrive (substitui o de mesmo nome) e, com RODAR=1, roda o ELF copiado e
# tira fotos da tela. Não use com outra bancada rodando (Tekken etc.).
# Uso: [FOTOS=n] bash ferramentas/bancada_wle/enviar.sh <arquivo> [RODAR=1]
#   FOTOS: quantas fotos depois de rodar (uma a cada 3 s; padrão 12)
#   RODAR_ELF=sotn.elf: com RODAR=1, roda esse ELF depois de copiar outro
#   arquivo (ex.: o estagio.txt; ver chefe.sh)
#
# Os botões seguem posições fixas das listas do wLE (confira as fotos):
#   dispositivos: mc0 mc1 hdd0 cdfs mass host MISC; mass:/APPS/: ../
#   PS2LINK/ RNRR/ SMW/ SOTN/ ... (SOTN_POSICAO, comum.sh); mass:/APPS/SOTN/: ../ bu00/ bu10/ recordings/
#   sotn.elf sotn_dados.elf sotn_log.elf (o wLE lista os ELFs antes dos outros
#   arquivos) ... Pasta ou ELF novo que entre antes muda a conta.
# A cópia não tem confirmação daqui (o host: do wLE é só leitura): o script
# espera tamanho/250 KB + 20 s e fotografa a tela (/tmp/bancada_envio_2.jpg).
set -u
[ $# -ge 1 ] || { echo "uso: $0 <arquivo> [RODAR=1]"; exit 1; }
AQUI="$(cd "$(dirname "$0")" && pwd)"
source "$AQUI/comum.sh"
ARQ="$(readlink -f "$1")"
[ -f "$ARQ" ] || { echo "falta $1"; exit 1; }
# ELF a rodar conferido antes da cópia (não depois de minutos de USB)
if [ "${2:-}" = "RODAR=1" ]; then
    case "${RODAR_ELF:-$(basename "$ARQ")}" in
        sotn.elf | sotn_log.elf) ;;
        *) echo "só sotn.elf/sotn_log.elf rodam"; exit 1 ;;
    esac
fi
# trava da bancada (a mesma do ps2_console_rede.sh); >> não apaga o arquivo
exec 9>>/tmp/ps2_bancada.lock
flock -n 9 || { echo "a bancada está em uso"; exit 1; }
pgrep -x ps2client >/dev/null && { echo "há um ps2client rodando (outra bancada?)"; exit 1; }
ps2client_wle_preparar || exit 1
PASTA=""
trap 'listen_parar; [ -n "$PASTA" ] && rm -rf "$PASTA"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
# pasta só com o arquivo: o host:/ lista o primeiro item logo abaixo de ../
PASTA="$(mktemp -d /tmp/bancada_envio.XXXX)" || exit 1
cp "$ARQ" "$PASTA/" || exit 1
host_abrir "$PASTA"
ps2tela /tmp/bancada_envio_1.jpg >/dev/null
P DOWN 0.4; P R1 1; P CIRCLE 1                     # Copy
P TRIANGLE 1.5; ir_para_sotn || exit 1
P R1 1
listen_novo "$PASTA"                               # conexão nova para a leitura
P CIRCLE 3                                          # Paste
TAM=$(stat -c%s "$ARQ"); sleep $(( TAM / 250000 + 20 ))
ps2tela /tmp/bancada_envio_2.jpg >/dev/null
echo "copiado? confira /tmp/bancada_envio_2.jpg (lista da pasta, sem a janela de cópia)"
if [ "${2:-}" = "RODAR=1" ]; then
    NOME="${RODAR_ELF:-$(basename "$ARQ")}"
    case "$NOME" in
        # ELFs antes dos outros arquivos: 4 sotn.elf, 5 sotn_dados.elf, 6 sotn_log.elf
        sotn.elf) N=4 ;;
        sotn_log.elf) N=6 ;;
        *) echo "só sotn.elf/sotn_log.elf rodam"; exit 1 ;;
    esac
    listen_parar
    P TRIANGLE 1; P CIRCLE 2                         # recarrega a pasta (cursor no topo)
    for i in $(seq 1 $N); do P DOWN; done
    ps2tela /tmp/bancada_envio_3.jpg >/dev/null       # cursor no ELF que vai rodar
    P CIRCLE 0.1
    fotos "${FOTOS:-12}" 3 /tmp/bancada_grade.jpg || exit 1
    echo "fotos em /tmp/bancada_grade.jpg (uma a cada 3 s; o ELF selecionado em /tmp/bancada_envio_3.jpg)"
fi
