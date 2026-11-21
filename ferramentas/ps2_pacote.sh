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
    bash "$AQUI/ferramentas/ps2_compilar.sh" > /tmp/sotn_pacote_jogo.log 2>&1 ||
        { tail -20 /tmp/sotn_pacote_jogo.log; exit 1; }
    LOG=1 bash "$AQUI/ferramentas/ps2_compilar.sh" > /tmp/sotn_pacote_log.log 2>&1 ||
        { tail -20 /tmp/sotn_pacote_log.log; exit 1; }
fi

mkdir -p "$PACOTE"
cp "$AQUI/ps2/teste/sotn.elf" "$AQUI/ps2/teste/sotn_log.elf" "$PACOTE/"
printf 'title=Castlevania SOTN (port nativo)\nboot=sotn.elf\n' > "$PACOTE/title.cfg"
cat > "$PACOTE/LEIA-ME.md" <<'FIM'
# Castlevania: Symphony of the Night — port nativo para PS2 (Retrogames)

Versão de TESTE (etapa 4): imagem e controle; ainda SEM SOM.

## No pendrive (exFAT ou FAT32)

```
APPS/SOTN/
  sotn.elf           o jogo (abre pelo OPL, aba Aplicativos)
  sotn_log.elf       o mesmo com log: grava sotn_log.txt nesta pasta (abrir pelo wLaunchELF)
  title.cfg          nome no OPL
  disks/             o SEU disco do Castlevania (USA, SLUS-00067):
    sotn.us.cue
    sotn.us.bin                  (faixa 1)
    sotn.us (Track 2).bin        (faixa 2)
    us/                          arquivos do disco extraídos (DRA.BIN, BIN/, ST/, ...)
```

O disco não vem junto: cada um usa a própria cópia.
FIM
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
mkdir -p "$DEST/disks"
for f in sotn.elf sotn_log.elf title.cfg LEIA-ME.md; do
    cp "$PACOTE/$f" "$DEST/$f.novo" && mv -f "$DEST/$f.novo" "$DEST/$f"
done
# disco: copia só o que falta ou mudou de tamanho (segue os links para ROM/)
copiou=0
while IFS= read -r -d '' f; do
    rel="${f#"$DECOMP/disks/"}"
    alvo="$DEST/disks/$rel"
    if [ ! -f "$alvo" ] || [ "$(stat -Lc %s "$f")" != "$(stat -c %s "$alvo")" ]; then
        mkdir -p "$(dirname "$alvo")"
        cp -L "$f" "$alvo"
        copiou=$((copiou + 1))
    fi
done < <(find -L "$DECOMP/disks" -type f \( -path "*/disks/us/*" -o -name "sotn.us*" \) -print0)
sync
echo "pendrive: $DEST atualizado ($copiou arquivo(s) do disco copiados)"
md5sum "$DEST/sotn.elf" "$DEST/sotn_log.elf" | sed "s|$DEST/||"
