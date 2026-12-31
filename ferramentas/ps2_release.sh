#!/usr/bin/env bash
# Monta os arquivos de uma release do GitHub (nunca o jogo):
#   RetroGames_CastlevaniaSOTN_PS2_<V>.zip            para jogar (APPS/SOTN sem o disco + licenças)
#   RetroGames_CastlevaniaSOTN_PS2_<V>_PT-BR.zip      o mesmo, em português (TRADUCAO=1)
#   RetroGames_CastlevaniaSOTN_PS2_<V>_depuracao.zip  sotn_log.elf (grava o log para reportar erro)
#   Criar_CastlevaniaSOTN_PS2.html                    o criador (pasta e/ou ISO, em inglês ou português)
#
# Uso: bash ferramentas/ps2_release.sh [--publicar]
#   saída: ../RELEASE/<V>/  (fora do git)
#   --publicar: cria a release <V> no GitHub (pré-lançamento) com os quatro arquivos, depois de
#               conferir que a main está enviada; o site pega o criador sozinho (pages.yml).
# A versão é a do build (V<nº de commits>): rode com tudo commitado (sem "+").
set -euo pipefail
AQUI="$(cd "$(dirname "$0")/.." && pwd)"   # Codigo/
RAIZ="$(cd "$AQUI/.." && pwd)"
PUBLICAR=0
[ "${1:-}" = --publicar ] && PUBLICAR=1
# shellcheck source=ferramentas/comum_pacote.sh
source "$AQUI/ferramentas/comum_pacote.sh"

if [ -n "$(git -C "$AQUI" status --porcelain --ignore-submodules -- . ':!ps2/teste')" ]; then
    echo "ERRO: há mudanças sem commit; a release tem de sair de um commit (versão sem '+')."
    git -C "$AQUI" status --short | head
    exit 1
fi

TMPD=$(mktemp -d)
trap 'rm -rf "$TMPD"' EXIT
compilar_limpo 0 "$TMPD/pt.log" TRADUCAO=1 || exit 1
cp "$AQUI/ps2/teste/sotn.elf" "$AQUI/ps2/teste/sotn_pt.elf"
compilar_limpo 0 "$TMPD/jogo.log" TRADUCAO=0 || exit 1
compilar_limpo 1 "$TMPD/log.log" TRADUCAO=0 || exit 1
[ "$(idioma_de "$AQUI/ps2/teste/sotn_pt.elf")$(idioma_de "$AQUI/ps2/teste/sotn.elf")" = pten ] ||
    { echo "ERRO: idioma trocado em ps2/teste/sotn_pt.elf ou sotn.elf"; exit 1; }
# a edição em português não pode levar gráfico do jogo (as imagens são montadas no PS2 com o disco do jogador)
# (no ELF que é entregue, sem símbolos: os 8 bytes de um trecho aparecem por acaso nos dados de depuração)
tirar_simbolos "$AQUI/ps2/teste/sotn_pt.elf" "$TMPD/prova_pt.elf"
python3 "$AQUI/ferramentas/traducao/prova_elf.py" "$TMPD/prova_pt.elf" || { echo "ERRO: gráfico do jogo no ELF em português"; exit 1; }
for e in "$AQUI/ps2/teste/sotn_pt.elf" "$AQUI/ps2/teste/sotn.elf" "$AQUI/ps2/teste/sotn_log.elf"; do
    if elf_de_teste "$e"; then echo "ERRO: $(basename "$e") é de teste"; exit 1; fi
done
VCOMPLETA=$(versao_de "$AQUI/ps2/teste/sotn.elf")
V="${VCOMPLETA%% *}"
[[ "$V" =~ ^V[0-9]+$ ]] || { echo "ERRO: versão estranha: '$VCOMPLETA'"; exit 1; }
for e in sotn_log sotn_pt; do
    [ "$(versao_de "$AQUI/ps2/teste/$e.elf")" = "$VCOMPLETA" ] || { echo "ERRO: versões diferentes ($e.elf)"; exit 1; }
done

# monta em $TMPD/saida e só no fim troca a pasta da versão (falha no meio não apaga a anterior)
FINAL="$RAIZ/RELEASE/$V"
OUT="$TMPD/saida"
J="$TMPD/jogar" JP="$TMPD/jogar_pt" D="$TMPD/depuracao"
mkdir -p "$OUT" "$J/APPS/SOTN" "$J/Licencas" "$D/APPS/SOTN"

# --- pacote para jogar
bash "$AQUI/kit/ferramentas/comprimir_elf.sh" "$AQUI/ps2/teste/sotn.elf" "$J/APPS/SOTN/sotn.elf"
tirar_simbolos "$AQUI/ps2/teste/sotn.elf" "$J/APPS/SOTN/sotn_dados.elf"
printf 'title=Castlevania SOTN (port nativo)\nboot=sotn.elf\n' > "$J/APPS/SOTN/title.cfg"
printf '%s\n' "$VCOMPLETA" > "$J/APPS/SOTN/VERSAO.txt"
sed "s/@VERSAO@/$V/" > "$J/APPS/SOTN/LEIA-ME.txt" <<'FIM'
Castlevania: Symphony of the Night — port nativo para PS2 (Retrogames) @VERSAO@
==============================================================================

O jogo roda nativo no PS2 (não é emulador). O disco NÃO vem junto: use a SUA
cópia americana (SLUS-00067) em .bin/.cue, com as duas faixas.

Mais fácil: o Criador (Criar_CastlevaniaSOTN_PS2.html, nas Releases ou no site)
confere o seu disco e monta a pasta e/ou a ISO para o OPL.

Sem o Criador, no pendrive (FAT32 ou exFAT):

  APPS/SOTN/
    sotn.elf        o jogo (abre pelo OPL, aba Aplicativos, ou pelo wLaunchELF)
    sotn_dados.elf  o jogo lê dados dele: deixe junto (não precisa abrir)
    title.cfg       nome no OPL
    VERSAO.txt      versão desta cópia
    disk1.cue       o SEU disco, renomeado:
    disk1.bin         faixa 1 (Track 1, dados)
    disk1_2.bin       faixa 2 (Track 2, áudio)

Dentro do disk1.cue, os nomes dos .bin também têm de ser disk1.bin e
disk1_2.bin. Sem o disco certo, o port mostra na tela o que falta.

O jogo salva no Memory Card do PS2 (mc0, pasta SOTNPS2), como no PS1.

AJUSTES (no começo): vídeo 240p (cabo AV) ou 480p (componente/HDMI), tela 4:3
ou 16:9 (no 480p), idioma das telas e trapaças. Modo novo pergunta "a imagem
apareceu?" (sem resposta em 10 s, volta). Fica em AJUSTES.TXT nesta pasta (na
ISO, no Memory Card, junto do save). No jogo, L2+R2+X troca 4:3/16:9.

Trapaças (GameShark): no jogo, L2+R2+SELECT abre a lista (o jogo pausa).
Cima/baixo escolhe, X liga/desliga, O volta. Vem uma lista pronta (vida,
MP, corações, ouro, experiência, atributos). Para usar a sua, ponha um
TRAPACAS.TXT nesta pasta, uma trapaça por linha:
  Nome = 80097BA0 270F + 80097BA2 0000
(códigos do Castlevania SOTN americano do PS1). Só valem os códigos dos dados
do Alucard (de 80097964 a 80097C97); os outros aparecem como inválidos. As
ligadas ficam no TRAPACAS.LIG, ao lado.

Erros: https://github.com/portretrogames/castlevaniasotnps2/issues
Site:  https://portretrogames.github.io/castlevaniasotnps2/

Castlevania: Symphony of the Night © 1997 Konami. Projeto de fãs, gratuito,
sem ligação com a Konami; proibido vender. Feito sobre o sotn-decomp
(AGPL-3.0): o código-fonte completo do port está no GitHub acima
(Licencas/ e THIRD-PARTY-NOTICES.txt neste pacote).
FIM
cp "$AQUI/LICENSE" "$J/Licencas/AGPL-3.0.txt"
cp "$AQUI"/ps2/licencas/*.txt "$J/Licencas/"
cp "$AQUI/THIRD-PARTY-NOTICES.txt" "$J/"
(cd "$J" && zip -qr9X "$OUT/RetroGames_CastlevaniaSOTN_PS2_${V}.zip" APPS Licencas THIRD-PARTY-NOTICES.txt)

# --- o mesmo pacote em português: só mudam os ELFs, o nome no OPL e o aviso no LEIA-ME
cp -r "$J" "$JP"
bash "$AQUI/kit/ferramentas/comprimir_elf.sh" "$AQUI/ps2/teste/sotn_pt.elf" "$JP/APPS/SOTN/sotn.elf"
tirar_simbolos "$AQUI/ps2/teste/sotn_pt.elf" "$JP/APPS/SOTN/sotn_dados.elf"
printf 'title=Castlevania SOTN PT-BR (port nativo)\nboot=sotn.elf\n' > "$JP/APPS/SOTN/title.cfg"
printf '%s PT-BR\n' "$VCOMPLETA" > "$JP/APPS/SOTN/VERSAO.txt"
python3 - "$JP/APPS/SOTN/LEIA-ME.txt" <<'FIM'
import sys
p = sys.argv[1]
t = open(p, encoding="utf-8").read()
a = "O jogo roda nativo no PS2"
assert t.count(a) == 1
t = t.replace(a, """EDIÇÃO EM PORTUGUÊS (PT-BR), BETA: menus, itens, descrições, falas e loja
traduzidos. Quem já tem a pasta APPS/SOTN com o disco: troque o sotn.elf e o
sotn_dados.elf por estes, os dois juntos. O save é o mesmo nas duas edições.

""" + a)
open(p, "w", encoding="utf-8").write(t)
FIM
(cd "$JP" && zip -qr9X "$OUT/RetroGames_CastlevaniaSOTN_PS2_${V}_PT-BR.zip" APPS Licencas THIRD-PARTY-NOTICES.txt)

# --- pacote de depuração
cp "$AQUI/ps2/teste/sotn_log.elf" "$D/APPS/SOTN/sotn_log.elf"   # com símbolos (log de exceção)
cat > "$D/APPS/SOTN/LEIA-ME-DEPURACAO.txt" <<FIM
Castlevania SOTN PS2 $V — versão de depuração

É o mesmo jogo, mas grava um log (sotn_log_$V.txt) nesta pasta: serve para
reportar erro. Copie o sotn_log.elf para a pasta APPS/SOTN do jogo (a que já
tem o disco) e abra pelo wLaunchELF: mass:/APPS/SOTN/sotn_log.elf
Depois do erro, mande o sotn_log_$V.txt junto do relato:
https://github.com/portretrogames/castlevaniasotnps2/issues/new?template=erro.yml
FIM
(cd "$D" && zip -qr9X "$OUT/RetroGames_CastlevaniaSOTN_PS2_${V}_depuracao.zip" APPS)

# --- criador (com o sotn.elf e o sotn_pt.elf que acabaram de ser compilados)
bash "$AQUI/ferramentas/ps2_criador.sh" --sem-compilar > "$TMPD/criador.log" 2>&1 ||
    { tail -15 "$TMPD/criador.log"; echo "ERRO no criador"; exit 1; }
cp "$RAIZ/ELF OU ISO TESTE/CRIADOR/Criar_CastlevaniaSOTN_PS2.html" "$OUT/"

# nada do jogo nos pacotes
for z in "$OUT"/*.zip; do
    if unzip -l "$z" | grep -iqE '\.(bin|cue|iso|mcr|str|xa)$|SLUS_|DRA\.BIN'; then
        echo "ERRO: $z tem arquivo do jogo"; exit 1
    fi
done
mkdir -p "$RAIZ/RELEASE"
rm -rf "$FINAL"
mv "$OUT" "$FINAL"
OUT="$FINAL"
ls -la "$OUT"
echo "release: $V ($VCOMPLETA) em $OUT"

if [ "$PUBLICAR" = 1 ]; then
    REPO=portretrogames/castlevaniasotnps2
    git -C "$AQUI" fetch -q origin main
    [ "$(git -C "$AQUI" rev-parse HEAD)" = "$(git -C "$AQUI" rev-parse origin/main)" ] ||
        { echo "ERRO: envie a main antes (git push origin main)"; exit 1; }
    # a tag não pode existir: o gh reusaria a tag velha e ignoraria o --target
    if git -C "$AQUI" ls-remote --exit-code --tags origin "refs/tags/$V" >/dev/null 2>&1; then
        echo "ERRO: a tag $V já existe no GitHub (faça um commit novo para a versão subir)"; exit 1
    fi
    git -C "$AQUI" tag -f "$V" HEAD
    git -C "$AQUI" push -q origin "refs/tags/$V"
    NOTAS="$RAIZ/RELEASE/notas_${V}.md"
    [ -f "$NOTAS" ] || { echo "ERRO: escreva as notas em $NOTAS"; exit 1; }
    gh release create "$V" --repo "$REPO" --verify-tag --prerelease \
        --title "Castlevania SOTN PS2 $V beta" --notes-file "$NOTAS" "$OUT"/*
    # o run do site do push da main pode terminar depois do run da release e publicar sem o
    # criador (04/12): mais um run do site no fim, com a release já criada
    sleep 90
    gh workflow run pages.yml --repo "$REPO" --ref main && echo "site: publicando de novo com o criador da $V"
fi
