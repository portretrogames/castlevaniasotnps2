#!/usr/bin/env bash
# Bancada com o PS2 dando boot no wLaunchELF (desde 22/11/2026; antes era o
# PS2Link). Funções comuns dos scripts desta pasta (use com "source").
#
# Como o PC manda arquivos ao PS2: no wLE, MISC -> PS2Net liga a rede
# (192.168.18.250) e o dispositivo host: do wLE passa a falar o protocolo do
# PS2Link com o "ps2client listen" do PC. Descobertas na bancada:
#   - o ps2client do ps2dev (2026) testa o PS2Link antes de servir e desiste
#     ("accepted the connection but does not answer"): compilamos uma cópia que
#     pula esse teste só no listen (ps2client_wle, abaixo);
#   - o host:/ só lista e lê direito numa conexão NOVA: o listen é reiniciado
#     depois de o wLE abrir o host:/ e de novo antes de colar;
#   - abrir o host:/ sem listen nenhum pode travar o wLE (precisa reset);
#   - o host: do wLE é só leitura (o Paste fica apagado): do PS2 para o PC,
#     não dá. Os logs se leem no editor de texto do wLE (na tela).
#   - o FTP do PS2Net aceita login mas não abre nenhuma pasta.
set -u
PS2_IP="${PS2_IP:-192.168.18.250}"
PS2CLIENT_WLE="${PS2CLIENT_WLE:-$HOME/ps2dev/ps2client_wle/bin/ps2client}"
# pasta da automação do PS2 (ps2ctl/ps2tela, LEIAME.md; em _BACKUPS desde 27/11/2026);
# outra com AUTOMACAO_PS2_DIR=. Sem ela, vale o ps2tela instalado (/usr/local/bin)
AUTOMACAO_PS2_DIR="${AUTOMACAO_PS2_DIR:-$HOME/PROJETOS/_BACKUPS/AUTOMACAO_PS2}"

P() { ps2ctl press "$1" >/dev/null; sleep "${2:-0.3}"; }

# ps2tela da pasta da automação (captura aberta em segundo plano, espera um
# quadro bom; ver "_BACKUPS/AUTOMACAO_PS2/LEIAME.md", "captura preta"), se existir
ps2tela() {
    local t="$AUTOMACAO_PS2_DIR/pc/ps2tela"
    if [ -x "$t" ]; then "$t" "$@" 9>&-; else command ps2tela "$@" 9>&-; fi
}

# compila (uma vez) o ps2client oficial com o teste do listen desligado (só
# para o caminho padrão; com PS2CLIENT_WLE próprio, ele já tem que existir)
ps2client_wle_preparar() {
    [ -x "$PS2CLIENT_WLE" ] && return 0
    local d="$HOME/ps2dev/ps2client_wle"
    [ "$PS2CLIENT_WLE" = "$d/bin/ps2client" ] || { echo "falta $PS2CLIENT_WLE"; return 1; }
    rm -rf "$d.tmp" && git clone -q --depth 1 https://github.com/ps2dev/ps2client.git "$d.tmp" || return 1
    sed -i 's/if ((what \& PS2LINK_CONNECT_REQUEST) \&\& ps2link_handshake(HANDSHAKE_TIMEOUT_MS) < 0) {/if ((what \& PS2LINK_CONNECT_REQUEST) \&\& commands[command].id != CMD_LISTEN \&\& ps2link_handshake(HANDSHAKE_TIMEOUT_MS) < 0) {/' "$d.tmp/src/ps2client.c"
    grep -q "CMD_LISTEN && ps2link_handshake" "$d.tmp/src/ps2client.c" || { echo "ps2client mudou: ajuste o sed"; return 1; }
    make -s -C "$d.tmp" >/dev/null && mv "$d.tmp" "$d"
}

# (o pkill -x usa expressão regular: caminho do ps2client sem [ ] ( ) +)
listen_parar() {
    pkill -f "laco_listen_wle"
    pkill -f -x "$PS2CLIENT_WLE -h $PS2_IP listen"
    sleep 1
    return 0
}

# listen novo servindo a pasta $1 (o laço tenta até o wLE abrir a porta);
# 9>&-: o listen não herda a trava da bancada
listen_novo() {
    listen_parar
    ( cd "$1" && nohup bash -c 'for i in $(seq 1 40); do timeout 900 "$1" -h "$2" listen && break; sleep 0.5; done # laco_listen_wle' \
        _ "$PS2CLIENT_WLE" "$PS2_IP" >> /tmp/bancada_listen.txt 2>&1 9>&- & )
    sleep 4
}

# reset -> wLE -> MISC/PS2Net -> FileBrowser no host:/ servindo a pasta $1
host_abrir() {
    listen_parar
    ps2ctl reset >/dev/null; sleep 25
    P CIRCLE 1.5; for i in 1 2 3 4 5 6; do P DOWN; done; P CIRCLE 1.5      # MISC
    for i in 1 2 3; do P DOWN; done; P CIRCLE 12                            # PS2Net
    P CIRCLE 1.5; for i in 1 2 3 4 5; do P DOWN; done; P CIRCLE 6           # host:/
    listen_novo "$1"
    P TRIANGLE 1.5; P CIRCLE 5                                              # lista
}

# do FileBrowser na lista de dispositivos (cursor no host:/) até mass:/APPS/SOTN/
# SOTN_POSICAO: quantas linhas abaixo do ../ fica o SOTN/ em mass:/APPS/ (hoje
# PS2LINK/ RNRR/ SMW/ SOTN/ = 4); pasta nova antes dele muda a conta e a cópia
# cai em outra pasta: confira /tmp/bancada_envio_2.jpg
ir_para_sotn() {
    local i n="${SOTN_POSICAO:-4}"
    [[ "$n" =~ ^[1-9][0-9]?$ ]] || { echo "SOTN_POSICAO inválida: $n" >&2; return 1; }
    P UP 0.4; P CIRCLE 2.5; P DOWN; P CIRCLE 2
    for i in $(seq 1 "$n"); do P DOWN; done; P CIRCLE 2
}

# fotos da tela a cada $2 s ($1 fotos) e uma grade em $3
fotos() {
    local n=${1:-12} d=${2:-3} saida=${3:-/tmp/bancada_grade.jpg} i
    rm -f /tmp/bancada_f_*.jpg
    for i in $(seq -w 1 "$n"); do sleep "$d"; ps2tela "/tmp/bancada_f_$i.jpg" >/dev/null; done
    python3 - "$saida" <<'EOF'
import glob, sys
from PIL import Image
fs = sorted(glob.glob("/tmp/bancada_f_*.jpg"))
if not fs:
    sys.exit("nenhuma foto (ps2tela falhou?)")
ims = [Image.open(f).resize((320, 180)) for f in fs]
W = Image.new("RGB", (320 * 4, 180 * ((len(ims) + 3) // 4)))
for i, im in enumerate(ims):
    W.paste(im, ((i % 4) * 320, (i // 4) * 180))
W.save(sys.argv[1])
EOF
}
