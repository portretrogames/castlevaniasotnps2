#!/usr/bin/env bash
# Monta a pasta do console (ELF OU ISO TESTE/APPS/SOTN) e, se houver um pendrive
# montado com a pasta APPS do OPL, copia para ele.
#
# Uso: bash ferramentas/ps2_pacote.sh [--sem-compilar] [raiz_do_pendrive]
#   sem raiz: procura /media/$USER/*/APPS (pasta de aplicativos do OPL)
#   ex.: bash ferramentas/ps2_pacote.sh /media/guilherme/PENDRIVE
#
# Compila sotn.elf (sem log) e sotn_log.elf (grava sotn_log.txt no pendrive).
# No pendrive vai também a pasta disks/ (o disco do PRÓPRIO usuário: cue, as duas
# faixas e os arquivos extraídos em disks/us, ~1,1 GB), só se ainda não estiver
# lá com o mesmo tamanho. Essa pasta NUNCA vai para o pacote de release.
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
    LIMPO=(env AUTO_START=0 PS2_SOFTWARE=0 FORCAR_IOP=0 ESTAGIO=)
    "${LIMPO[@]}" LOG=0 bash "$AQUI/ferramentas/ps2_compilar.sh" > "$TMPD/jogo.log" 2>&1 ||
        { grep -E " error|ERRO|FAILED" "$TMPD/jogo.log" | head -20; tail -20 "$TMPD/jogo.log"; exit 1; }
    "${LIMPO[@]}" LOG=1 bash "$AQUI/ferramentas/ps2_compilar.sh" > "$TMPD/log.log" 2>&1 ||
        { grep -E " error|ERRO|FAILED" "$TMPD/log.log" | head -20; tail -20 "$TMPD/log.log"; exit 1; }
fi

mkdir -p "$PACOTE"
cp "$AQUI/ps2/teste/sotn.elf" "$AQUI/ps2/teste/sotn_log.elf" "$PACOTE/"
# versão gravada no ELF pelo ps2_main.c ("SOTN-PS2 V19 (abc1234)")
versao_de() {
    { LC_ALL=C grep -a -o -E 'SOTN-PS2 V[0-9]+ \([0-9a-f]+\)\+?' "$1" || true; } |
        sed 's/^SOTN-PS2 //' | sort -u | head -1
}
VERSAO=$(versao_de "$PACOTE/sotn.elf")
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
  sotn.elf           o jogo (abre pelo OPL, aba Aplicativos)
  sotn_log.elf       o mesmo com log: grava sotn_log_<versão>.txt nesta pasta (abrir pelo wLaunchELF)
  title.cfg          nome no OPL (com a versão)
  VERSAO.txt         versão desta cópia
  disks/             o SEU disco do Castlevania (USA, SLUS-00067):
    sotn.us.cue
    sotn.us.bin                  (faixa 1)
    sotn.us (Track 2).bin        (faixa 2)
    us/                          arquivos do disco extraídos (DRA.BIN, BIN/, ST/, ...)
```

O disco não vem junto: cada um usa a própria cópia.
FIM
echo "versão: $VERSAO"
md5sum "$PACOTE/sotn.elf" "$PACOTE/sotn_log.elf" | sed "s|$PACOTE/||"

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
# (o disco USA tem 296 arquivos; conferido com ferramentas/listar_cd.py)
for f in sotn.us.cue sotn.us.bin "sotn.us (Track 2).bin" us/DRA.BIN us/SLUS_000.67 \
         us/BIN us/BOSS us/SERVANT us/ST us/SD us/VAB us/XA; do
    [ -e "$DECOMP/disks/$f" ] || { echo "falta $DECOMP/disks/$f (rode ferramentas/pc_compilar.sh console)"; exit 1; }
done
N_US=$(find "$DECOMP/disks/us" -type f | wc -l)
[ "$N_US" -ge 296 ] || { echo "disks/us tem só $N_US arquivos (esperado 296): extração incompleta"; exit 1; }
mkdir -p "$DEST/disks"
# sobras de uma cópia interrompida antes
find "$DEST" -name "*.novo" -type f -delete
# cp/mv com || exit: no lado esquerdo de && o set -e não para o script
copiar() { # <origem> <destino>
    cp -L "$1" "$2.novo" || { rm -f "$2.novo"; echo "ERRO copiando $1"; exit 1; }
    mv -f "$2.novo" "$2" || { rm -f "$2.novo"; echo "ERRO trocando $2"; exit 1; }
}
for f in sotn.elf sotn_log.elf title.cfg VERSAO.txt LEIA-ME.md; do
    copiar "$PACOTE/$f" "$DEST/$f"
done
# disco: copia só o que falta ou mudou de tamanho (segue os links para ROM/).
# Arquivo do mesmo tamanho com conteúdo diferente não é detectado (comparar
# 1 GB a cada cópia no USB demoraria): na dúvida, apague a pasta no pendrive.
copiou=0
while IFS= read -r -d '' f; do
    rel="${f#"$DECOMP/disks/"}"
    alvo="$DEST/disks/$rel"
    if [ ! -f "$alvo" ] || [ "$(stat -Lc %s "$f")" != "$(stat -c %s "$alvo")" ]; then
        mkdir -p "$(dirname "$alvo")"
        copiar "$f" "$alvo"   # .novo e troca: interromper não deixa arquivo pela metade
        copiou=$((copiou + 1))
    fi
done < <(find -L "$DECOMP/disks" -type f \( -path "*/disks/us/*" -o -name "sotn.us*" \) -print0)
sync
echo "pendrive: $DEST atualizado para $VERSAO ($copiou arquivo(s) do disco copiados)"
md5sum "$DEST/sotn.elf" "$DEST/sotn_log.elf" | sed "s|$DEST/||"
