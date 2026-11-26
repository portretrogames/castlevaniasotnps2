#!/usr/bin/env bash
# Edição de teste para jogar em outro PS2: menu de trapaças (SELECT+L3) e um
# cartão que começa com saves de verdade perto dos chefes. Monta
# "ELF OU ISO TESTE/APPS/SOTN_TESTE" (copiar o conteúdo para mass:/APPS/SOTN/,
# ao lado do disk1.*; ver LEIA-ME.txt que vai junto).
#
# Uso: bash ferramentas/ps2_pacote_teste.sh
#
# - sotn.elf comprimido + sotn_dados.elf: TRAPACAS=1 (ps2_compilar.sh), sem log
# - sotn_log.elf: o mesmo com log no pendrive
# - SOTN_CHEFES.MCR: 15 saves de ../saves_teste (montar_cartao_chefes.py).
#   Os saves são do usuário (fantasyanime): ficam fora do git e do pacote de
#   release; vão só nesta pasta de teste.
# A edição de teste grava em mc0:/SOTNTST/ (o save do jogo normal, em
# mc0:/SOTNPS2/, não é tocado).
set -euo pipefail

AQUI="$(cd "$(dirname "$0")/.." && pwd)"   # Codigo/
RAIZ="$(cd "$AQUI/.." && pwd)"
PACOTE="$RAIZ/ELF OU ISO TESTE/APPS/SOTN_TESTE"
SAVES="$RAIZ/saves_teste"
EE="${PS2DEV:-$HOME/ps2dev/ps2dev}/ee/bin"

# os saves do cartão, na ordem do jogo (um por chefe/área)
CARTAO=(02_muralha_doppelganger 04_capela 06_torre_relogio 07_coliseu_bo2
        08_biblioteca2 09_cavernas 10_olrox_bo0 11_mina_cerbero_bo7
        12_catacumbas 13_succubus 14_richter_bo6 15_invertido1 16_invertido2
        17_galamoth_rbo8 18_shaft_dracula_rbo6)

TMPD=$(mktemp -d)
trap 'rm -rf "$TMPD"' EXIT
# flags de diagnóstico zeradas (como no ps2_pacote.sh); só TRAPACAS ligado
LIMPO=(env AUTO_START=0 PS2_SOFTWARE=0 FORCAR_IOP=0 LOG_IMEDIATO=0 SUJAR_RAM=0
       CHECA_ALINHAMENTO=0 SEM_XA=0 SEM_SOM=0 ESTAGIO= SAVE= TRAPACAS=1)
for log in 0 1; do
    if ! "${LIMPO[@]}" LOG=$log bash "$AQUI/ferramentas/ps2_compilar.sh" > "$TMPD/b$log.log" 2>&1; then
        grep -E " error|ERRO|FAILED" "$TMPD/b$log.log" | head -20 || true
        tail -20 "$TMPD/b$log.log"
        echo "ERRO: build da edição de teste (LOG=$log) falhou"
        exit 1
    fi
done

# monta numa pasta nova ao lado e só troca no fim: uma falha no meio (save
# faltando, compressão) não apaga o pacote anterior
FINAL="$PACOTE"
PACOTE="$FINAL.novo"
# uma troca interrompida antes (só o .velho sobrou): volta com ele
if [ ! -d "$FINAL" ] && [ -d "$FINAL.velho" ]; then
    mv "$FINAL.velho" "$FINAL"
fi
rm -rf "$PACOTE"
mkdir -p "$PACOTE"
bash "$AQUI/ferramentas/ps2_comprimir.sh" "$AQUI/ps2/teste/sotn.elf" "$PACOTE/sotn.elf"
"$EE/mips64r5900el-ps2-elf-strip" -o "$PACOTE/sotn_dados.elf" "$AQUI/ps2/teste/sotn.elf"
cp "$AQUI/ps2/teste/sotn_log.elf" "$PACOTE/"

ARQS=()
for s in "${CARTAO[@]}"; do
    [ -f "$SAVES/$s.mcr" ] || { echo "ERRO: falta $SAVES/$s.mcr"; exit 1; }
    ARQS+=("$SAVES/$s.mcr")
done
python3 "$AQUI/ferramentas/montar_cartao_chefes.py" "$PACOTE/SOTN_CHEFES.MCR" "${ARQS[@]}"

versao_de() {
    { LC_ALL=C grep -a -o -E 'SOTN-PS2 V[0-9]+ \([0-9a-f]+\)\+?' "$1" || true; } |
        sed 's/^SOTN-PS2 //' | sort -u | head -1
}
VERSAO=$(versao_de "$PACOTE/sotn_dados.elf")
[ -n "$VERSAO" ] || { echo "ERRO: sotn_dados.elf sem versão"; exit 1; }
[ "$VERSAO" = "$(versao_de "$PACOTE/sotn_log.elf")" ] ||
    { echo "ERRO: sotn.elf e sotn_log.elf de versões diferentes"; exit 1; }
TITULO="Castlevania SOTN ${VERSAO%% *}"
[[ "$VERSAO" == *+ ]] && TITULO+="+"
printf 'title=%s TESTE\nboot=sotn.elf\n' "$TITULO" > "$PACOTE/title.cfg"
printf '%s TESTE (trapacas)\n' "$VERSAO" > "$PACOTE/VERSAO.txt"

# texto sem acentos: lido no editor do wLaunchELF também
cat > "$PACOTE/LEIA-ME.txt" <<'FIM'
CASTLEVANIA SOTN PS2 - EDICAO DE TESTE (Retrogames)
===================================================

COMO INSTALAR
  Copie TODOS os arquivos desta pasta para mass:/APPS/SOTN/ do pendrive,
  ao lado do disk1.cue, disk1.bin e disk1_2.bin (o seu disco).
  Abra o sotn.elf pelo OPL (Aplicativos, aparece com "TESTE" no nome) ou
  pelo wLaunchELF. O sotn_log.elf e o mesmo jogo gravando um log na pasta.

SAVES PERTO DOS CHEFES
  Esta edicao usa um memory card proprio: mc0:/SOTNTST/ (o save do jogo
  normal, em SOTNPS2, nao e tocado). Na primeira vez ele ja vem com 15
  saves (arquivo SOTN_CHEFES.MCR). No menu do jogo, "File Select":
    00 Muralha externa (Doppelganger)    08 Catacumbas (Legiao)
    01 Capela real (Hipogrifo)           09 Sucubo
    02 Torre do relogio (Karasuman)      10 Antes do Richter
    03 Coliseu (Minotauro/Lobisomem)     11 Castelo invertido 1
    04 Biblioteca 2                      12 Castelo invertido 2 (Morte)
    05 Cavernas (Scylla)                 13 Antes do Galamoth
    06 Perto do teleporte do Olrox       14 Antes do Shaft/Dracula
    07 Mina (Cerbero)
  Quando o jogo salvar, tudo vai para o mc0:/SOTNTST/.

MENU DE TRAPACAS
  Segure L3 (aperte o analogico esquerdo) e aperte SELECT, jogando.
  Cima/baixo escolhe, esquerda/direita troca o chefe ou a fase,
  X executa, TRIANGULO fecha. Com o menu aberto o Alucard nao leva dano.
    Invencivel (liga/desliga)       Todas as reliquias
    Encher HP/MP/coracoes           Todos os itens (+1 de cada)
    Status no maximo (99)           Ir para chefe (17 chefes)
    Subir 1 / 10 niveis             Ir para fase (normal e invertido)
  "Ir para" usa a porta de entrada da fase. Sem ter chegado nela pela
  historia (castelo invertido logo no comeco, por exemplo) a fase pode
  ficar diferente do normal: e so para teste.

SE ALGO DER ERRADO
  Rode o sotn_log.elf: ele grava sotn_log_<versao>.txt e
  sotn_vigia_<versao>.txt nesta pasta. Traga o pendrive.
FIM
rm -rf "$FINAL.velho"
if [ -d "$FINAL" ]; then
    mv "$FINAL" "$FINAL.velho"
fi
if ! mv "$PACOTE" "$FINAL"; then
    [ -d "$FINAL.velho" ] && mv "$FINAL.velho" "$FINAL"
    echo "ERRO: não instalou o pacote novo (o anterior foi mantido)"
    exit 1
fi
rm -rf "$FINAL.velho"
echo "edição de teste: $VERSAO"
ls -la "$FINAL"
