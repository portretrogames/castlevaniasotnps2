#!/usr/bin/env bash
# Monta a pasta do console (ELF OU ISO TESTE/APPS/SOTN) e, se houver um pendrive
# montado com a pasta APPS do OPL, copia para ele.
#
# Uso: bash ferramentas/ps2_pacote.sh [--sem-compilar] [raiz_do_pendrive]
#   sem raiz: procura /media/$USER/*/APPS (pasta de aplicativos do OPL)
#   ex.: bash ferramentas/ps2_pacote.sh /media/guilherme/PENDRIVE
#
# Compila sotn.elf (sem log) e sotn_log.elf (grava sotn_log_<versão>.txt).
# No pendrive vai também o disco do PRÓPRIO usuário no padrão dos ports, ao lado
# do ELF: disk1.cue, disk1.bin (faixa 1) e disk1_2.bin (faixa 2), só se ainda
# não estiver lá com o mesmo tamanho. O disco NUNCA vai para o pacote de release.
# A pasta disks/ antiga (com disks/us extraída) não é mais usada: pode apagar.
set -euo pipefail

AQUI="$(cd "$(dirname "$0")/.." && pwd)"   # Codigo/
RAIZ="$(cd "$AQUI/.." && pwd)"
DECOMP="$AQUI/referencia/sotn-decomp"
PACOTE="$RAIZ/ELF OU ISO TESTE/APPS/SOTN"

COMPILAR=1
if [ "${1:-}" = --sem-compilar ]; then
    COMPILAR=0
    shift
fi
RAIZ_PEN="${1:-}"

if [ "$COMPILAR" = 1 ]; then
    # ambiente fixo: uma variável de teste exportada no terminal (AUTO_START,
    # ESTAGIO...) não pode ir parar no ELF do pendrive
    TMPD=$(mktemp -d)
    trap 'rm -rf "$TMPD"' EXIT
    LIMPO=(env AUTO_START=0 PS2_SOFTWARE=0 FORCAR_IOP=0 LOG_IMEDIATO=0 SUJAR_RAM=0 CHECA_ALINHAMENTO=0 SEM_XA=0 SEM_SOM=0 TRAPACAS=0 ESTAGIO= SAVE=)
    "${LIMPO[@]}" LOG=0 bash "$AQUI/ferramentas/ps2_compilar.sh" > "$TMPD/jogo.log" 2>&1 ||
        { grep -E " error|ERRO|FAILED" "$TMPD/jogo.log" | head -20; tail -20 "$TMPD/jogo.log"; exit 1; }
    "${LIMPO[@]}" LOG=1 bash "$AQUI/ferramentas/ps2_compilar.sh" > "$TMPD/log.log" 2>&1 ||
        { grep -E " error|ERRO|FAILED" "$TMPD/log.log" | head -20; tail -20 "$TMPD/log.log"; exit 1; }
fi

# o ps2_pacote_teste.sh compila no mesmo lugar: com --sem-compilar, um ELF da
# edição de teste não pode virar o pacote. Marcador: a pasta do cartão dela
# ("SOTNTST", ps2_cartao.c), que toda edição de teste usa.
for e in "$AQUI/ps2/teste/sotn.elf" "$AQUI/ps2/teste/sotn_log.elf"; do
    [ -f "$e" ] || { echo "ERRO: falta $e"; exit 1; }
    if LC_ALL=C grep -q -a -e "SOTNTST" -e "== TRAPACAS ==" "$e"; then
        echo "ERRO: $(basename "$e") é da edição de teste (TRAPACAS): rode sem --sem-compilar"
        exit 1
    fi
done
mkdir -p "$PACOTE"
# sotn.elf vai comprimido (boot mais rápido do pendrive) e, ao lado, o mesmo
# ELF sem compressão como sotn_dados.elf, de onde o jogo relê o .data dos
# overlays. O sotn_log.elf (teste) vai sem compressão e relê de si mesmo.
bash "$AQUI/ferramentas/ps2_comprimir.sh" "$AQUI/ps2/teste/sotn.elf" "$PACOTE/sotn.elf"
"${PS2DEV:-$HOME/ps2dev/ps2dev}/ee/bin/mips64r5900el-ps2-elf-strip" \
    -o "$PACOTE/sotn_dados.elf" "$AQUI/ps2/teste/sotn.elf"
cp "$AQUI/ps2/teste/sotn_log.elf" "$PACOTE/"
# versão gravada no ELF pelo ps2_main.c ("SOTN-PS2 V19 (abc1234)"); no
# comprimido o texto não aparece, então vale a do sotn_dados.elf
versao_de() {
    { LC_ALL=C grep -a -o -E 'SOTN-PS2 V[0-9]+ \([0-9a-f]+\)\+?' "$1" || true; } |
        sed 's/^SOTN-PS2 //' | sort -u | head -1
}
VERSAO=$(versao_de "$PACOTE/sotn_dados.elf")
VERSAO_LOG=$(versao_de "$PACOTE/sotn_log.elf")
if [ "$VERSAO" != "$VERSAO_LOG" ]; then
    echo "ERRO: sotn.elf (${VERSAO:-sem versão}) e sotn_log.elf (${VERSAO_LOG:-sem versão}) de versões diferentes"
    exit 1
fi
if [ -n "$VERSAO" ]; then
    TITULO="Castlevania SOTN ${VERSAO%% *}"
    [[ "$VERSAO" == *+ ]] && TITULO+="+"
else
    VERSAO="sem versão"
    TITULO="Castlevania SOTN"
fi
printf 'title=%s\nboot=sotn.elf\n' "$TITULO" > "$PACOTE/title.cfg"
printf '%s\n' "$VERSAO" > "$PACOTE/VERSAO.txt"
cat > "$PACOTE/LEIA-ME.md" <<'FIM'
# Castlevania: Symphony of the Night — port nativo para PS2 (Retrogames)

Versão de TESTE (etapa 5): imagem, controle e som. A versão está em VERSAO.txt, no
nome do OPL e no nome do log (sotn_log_V21.txt, por exemplo).

## No pendrive (exFAT ou FAT32)

```
APPS/SOTN/
  sotn.elf           o jogo, comprimido (abre pelo OPL, aba Aplicativos)
  sotn_dados.elf     o mesmo jogo sem compressão: o sotn.elf lê dados dele (não abrir)
  sotn_log.elf       o mesmo com log: grava sotn_log_<versão>.txt nesta pasta (abrir pelo wLaunchELF)
  title.cfg          nome no OPL (com a versão)
  VERSAO.txt         versão desta cópia
  disk1.cue          o SEU disco do Castlevania (USA, SLUS-00067), renomeado:
  disk1.bin            faixa 1 (dados)
  disk1_2.bin          faixa 2 (áudio)
```

O disco não vem junto: cada um usa a própria cópia (no .cue, os nomes dos .bin
têm de ser disk1.bin e disk1_2.bin). Sem disk1.cue o port usa qualquer .cue que
estiver na pasta. A pasta disks/ das versões antigas não é mais necessária.
FIM
echo "versão: $VERSAO"
md5sum "$PACOTE/sotn.elf" "$PACOTE/sotn_dados.elf" "$PACOTE/sotn_log.elf" | sed "s|$PACOTE/||"

# pendrive: a raiz dada ou o 1º /media/$USER/*/APPS (pasta de aplicativos do OPL)
DEST=
if [ -n "$RAIZ_PEN" ]; then
    [ -d "$RAIZ_PEN" ] || { echo "pasta do pendrive não existe: $RAIZ_PEN"; exit 1; }
    DEST="$RAIZ_PEN/APPS/SOTN"
else
    for d in /media/"$USER"/*/APPS /run/media/"$USER"/*/APPS; do
        [ -d "$d" ] && { DEST="$d/SOTN"; break; }
    done
fi
if [ -z "$DEST" ]; then
    echo "Pendrive não encontrado (procurei /media/$USER/*/APPS). Com ele montado, rode:"
    echo "  bash ferramentas/ps2_pacote.sh --sem-compilar /media/$USER/NOME_DO_PENDRIVE"
    exit 0
fi
# o disco tem de estar inteiro antes de publicar qualquer coisa no pendrive
for f in sotn.us.cue sotn.us.bin "sotn.us (Track 2).bin"; do
    [ -e "$DECOMP/disks/$f" ] || { echo "falta $DECOMP/disks/$f (rode ferramentas/pc_compilar.sh console)"; exit 1; }
done
mkdir -p "$DEST"
# sobras de uma cópia interrompida antes
find "$DEST" -name "*.novo" -type f -delete
# cp/mv com || exit: no lado esquerdo de && o set -e não para o script
copiar() { # <origem> <destino>
    cp -L "$1" "$2.novo" || { rm -f "$2.novo"; echo "ERRO copiando $1"; exit 1; }
    mv -f "$2.novo" "$2" || { rm -f "$2.novo"; echo "ERRO trocando $2"; exit 1; }
}
# disco: copia só o que falta ou mudou de tamanho (segue os links para ROM/).
# Arquivo do mesmo tamanho com conteúdo diferente não é detectado (comparar
# 1 GB a cada cópia no USB demoraria): na dúvida, apague a pasta no pendrive.
copiou=0
for par in "sotn.us.bin:disk1.bin" "sotn.us (Track 2).bin:disk1_2.bin"; do
    f="$DECOMP/disks/${par%%:*}"
    alvo="$DEST/${par##*:}"
    if [ ! -f "$alvo" ] || [ "$(stat -Lc %s "$f")" != "$(stat -c %s "$alvo")" ]; then
        copiar "$f" "$alvo"   # .novo e troca: interromper não deixa arquivo pela metade
        copiou=$((copiou + 1))
    fi
done
# depois das faixas: o .cue com os nomes do padrão e, por fim, o jogo (uma
# cópia interrompida não deixa ELF novo apontando para faixa que não chegou)
bash "$AQUI/ferramentas/cue_disk1.sh" "$DECOMP/disks/sotn.us.cue" > "$DEST/disk1.cue.novo" &&
    mv -f "$DEST/disk1.cue.novo" "$DEST/disk1.cue" || { echo "ERRO no disk1.cue"; exit 1; }
# sotn_dados.elf antes do sotn.elf: o par fica do mesmo build (de outro build
# o jogo ignora o sotn_dados.elf, mas aí os overlays não são relidos)
for f in sotn_dados.elf sotn.elf sotn_log.elf title.cfg VERSAO.txt LEIA-ME.md; do
    copiar "$PACOTE/$f" "$DEST/$f"
done
[ -d "$DEST/disks" ] && echo "AVISO: a pasta antiga $DEST/disks não é mais usada (pode apagar; ~1,1 GB)"
sync
echo "pendrive: $DEST atualizado para $VERSAO ($copiou arquivo(s) do disco copiados)"
md5sum "$DEST/sotn.elf" "$DEST/sotn_dados.elf" "$DEST/sotn_log.elf" | sed "s|$DEST/||"
