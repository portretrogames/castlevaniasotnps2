#!/usr/bin/env bash
# Compila o port para o PS2 (EE) — etapa 2: backend vazio (sem tela, sem som).
#
# Uso:
#   bash ferramentas/ps2_compilar.sh            # compila
#   AUTO_START=1 bash ferramentas/ps2_compilar.sh   # "aperta" START sozinho (teste)
#   ESTAGIO=nz0 bash ferramentas/ps2_compilar.sh    # entra direto numa área (teste)
#   ESTAGIO=np3-save LOG=1 bash ...                 # começa na sala de save (teste do memory card)
#   SAVE=../saves_teste/14_richter_bo6.mcr bash ... # cartão de teste (nada vai para o mc0);
#   SAVE=... ESTAGIO=bo6 bash ...                   # com ESTAGIO: o save é aplicado na fase
#   PS2_SOFTWARE=1 bash ferramentas/ps2_compilar.sh # desenho por software (referência)
#   LOG=1 bash ferramentas/ps2_compilar.sh          # grava sotn_log.txt no pendrive
#   FORCAR_IOP=1 bash ferramentas/ps2_compilar.sh   # caminho do console no PCSX2 (IOP+USB)
#   KIT_TESTE_VIDEO=0 bash ...  # modo de vídeo do teste (kit 0.17.0): 0 480p 4:3, 1 480p 16:9,
#                               # 2 240p 4:3, 3 480i 4:3 (o quadro do 240p); ver ferramentas/bancada_video.sh
#   TRADUCAO=1 bash ...         # textos em português (ps2/traducao/pt-br/, docs/TRADUCAO.md)
# Antes, uma vez: bash ferramentas/pc_compilar.sh console (extrai o disco e os assets).
#
# Saída: Codigo/ps2/teste/sotn.elf (ou sotn_log.elf), com disks/ ao lado (link), pronto
# para o PCSX2 (host:) — ver ferramentas/ps2_pcsx2.sh.
set -euo pipefail

AQUI="$(cd "$(dirname "$0")/.." && pwd)"   # Codigo/
if [ -n "${SAVE:-}" ]; then                   # antes do cd (caminho relativo)
    [ -f "$SAVE" ] || { echo "ERRO: SAVE=$SAVE não existe" >&2; exit 1; }
    SAVE="$(realpath "$SAVE")"
fi
DECOMP="$AQUI/referencia/sotn-decomp"
export PS2DEV="${PS2DEV:-$HOME/ps2dev/ps2dev}" PS2SDK="${PS2SDK:-$HOME/ps2dev/ps2dev/ps2sdk}"
export PATH="$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$HOME/.local/go/bin:$HOME/.cargo/bin:$PATH"

# Mudanças no CMake da decomp/PsyZ (ps2/patches). Se a versão atual do patch
# já está aplicada, segue; se não está nada aplicado, aplica; se há uma versão
# velha aplicada, para (não mistura): limpe com git checkout e rode de novo.
aplicar() { # <pasta do git> <patch>
    if git -C "$1" apply --reverse --check "$2" 2>/dev/null; then
        return 0                                   # já aplicado
    elif git -C "$1" apply --check "$2" 2>/dev/null; then
        git -C "$1" apply "$2" && echo "aplicado: $(basename "$2")"
    else
        {
            echo "ERRO: $(basename "$2") não aplica em $1 (versão antiga aplicada?)."
            echo "      Desfaça só o patch antigo: pegue a versão anterior no git do"
            echo "      Codigo (git show HEAD~1:ps2/patches/$(basename "$2") > /tmp/velho.patch)"
            echo "      e rode: git -C \"$1\" apply -R /tmp/velho.patch"
            echo "      (não use checkout -- . : apagaria outras mudanças suas)"
        } >&2
        exit 1
    fi
}
cd "$DECOMP"
aplicar "$DECOMP" "$AQUI/ps2/patches/sotn-decomp.patch"
aplicar "$DECOMP/tools/psyz" "$AQUI/ps2/patches/psyz.patch"

# -O2 no código de PS1: o jogo escreve além de campos de struct e de vetores
# de propósito e faz type punning. -fno-strict-aliasing/-fwrapv e
# -fno-aggressive-loop-optimizations evitam que o gcc "otimize" supondo C bem
# comportado (ele avisou que cortaria laços em save_mgr.h, e_lava.c,
# giantbro_helpers_2.h). Os avisos de stringop deixam de ser erro no CMakeLists.
CFLAGS_PS2="-fno-strict-aliasing -fwrapv -fno-aggressive-loop-optimizations"
[ "${AUTO_START:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_AUTO_START"
# TRAPACAS=1: edição de teste (menu de trapaças com SELECT+L3, cartão próprio
# em mc0:/SOTNTST começando com os saves dos chefes; ps2_pacote_teste.sh)
[ "${TRAPACAS:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_TRAPACAS"
[ "${PS2_SOFTWARE:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_SOFTWARE"
# LOG_IMEDIATO=1 (com LOG=1): cada linha do log vai ao pendrive na hora, para
# achar onde o console trava (bem mais lento; só diagnóstico)
[ "${LOG_IMEDIATO:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_LOG_IMEDIATO"
# SUJAR_RAM=1: enche a RAM livre de lixo no boot (o PCSX2 zera, o console não),
# para achar no emulador bug de memória não inicializada (só diagnóstico)
[ "${SUJAR_RAM:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_SUJAR_RAM"
# CHECA_ALINHAMENTO=1: avisa acesso desalinhado do código recompilado (no
# console é Address Error; no PCSX2 passa) (só diagnóstico)
[ "${CHECA_ALINHAMENTO:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_CHECA_ALINHAMENTO"
# SEM_XA=1: o leitor de música/vídeo do disco não lê nada (só diagnóstico)
[ "${SEM_XA:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_SEM_XA"
# SEM_SOM=1: sem audsrv nem thread de som (só diagnóstico)
[ "${SEM_SOM:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_SEM_SOM"
# SPU_SOFT=1: a SPU do PS1 toda em software no EE (PsyZ, como até a V15x),
# em vez de no chip de som do PS2 (ps2_spu2.c). Para comparar.
[ "${SPU_SOFT:-0}" = 1 ] && CFLAGS_PS2+=" -DPS2_SPU_SOFTWARE"
# Vão por -DPS2_CFLAGS_EXTRA (patch no CMakeLists: add_compile_options, relido a
# cada configuração; -DCMAKE_C_FLAGS substituiria os flags do ps2dev.cmake).
# Uma pasta de build por variante, para trocar de variante sem recompilar tudo.
B=build/ps2
[ "${AUTO_START:-0}" = 1 ] && B=build/ps2_auto
[ "${PS2_SOFTWARE:-0}" = 1 ] && B="${B}_sw"
[ "${SPU_SOFT:-0}" = 1 ] && B="${B}_spusw"
[ "${LOG:-0}" = 1 ] && B="${B}_log"

# Versão no log e no OPL: V<nº de commits> (<commit>); "+" = código mudado sem
# commit (fora da pasta de teste). Compile depois do commit para sair limpa.
if git -C "$AQUI" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    VERSAO="V$(git -C "$AQUI" rev-list --count HEAD) ($(git -C "$AQUI" rev-parse --short HEAD))"
    # mudança sem commit ou arquivo novo ainda fora do git
    if [ -n "$(git -C "$AQUI" status --porcelain --ignore-submodules -- . ':!ps2/teste')" ]; then
        VERSAO="${VERSAO}+"
    fi
else
    VERSAO=""   # sem git (cópia solta): o ELF diz "sem versão"
fi
echo "versão: $VERSAO"

# Parte 6: overlays com funções ainda em assembly no sotn-decomp entram
# recompiladas (ps2/cmake/recomp.cmake). O .s vem do splat, que lê o disco.
# As armas (asm/us/weapon, config/splat.us.weapon.yaml) entram no mesmo laço:
# os dados em assembly delas viram dados_w_XXX.s (ps2/ferramentas/recomp/armas.py).
for par in st/rno4:strno4 boss/bo0:bobo0 boss/bo2:bobo2 boss/bo4:bobo4 \
        boss/bo6:bobo6 boss/bo7:bobo7 boss/rbo1:borbo1 boss/rbo2:borbo2 \
        boss/rbo6:borbo6 boss/rbo8:borbo8 weapon:weapon; do
    # marcador gravado só depois do split inteiro: extração interrompida ou
    # yaml mudado = splat de novo (o recomp.py também falha se faltar um .s)
    marca="asm/us/${par%%:*}/.splat_ps2"
    yaml="config/splat.us.${par#*:}.yaml"
    # as armas também precisam do undefined_syms_auto (lido pelo armas.py)
    falta_syms=0
    if [ "$par" = weapon:weapon ] && [ ! -f build/us/config/undefined_syms_auto.us.weapon.txt ]; then
        falta_syms=1
    fi
    if [ ! -f "$marca" ] || [ "$yaml" -nt "$marca" ] || [ "$falta_syms" = 1 ]; then
        echo "splat: ${par#*:}"
        rm -f "$marca"
        .venv/bin/python3 -m splat split "$yaml" >/dev/null
        touch "$marca"
    fi
done

# trapaças GameShark (kit 0.14.0): tabela endereço do PS1 -> variável do port,
# só das variáveis de ps2/ferramentas/trapacas_vars.txt (layout conferido, sem
# ponteiro). Gerada antes de ligar; depois de ligar o tamanho é conferido no ELF.
MAPA="$B/trapacas_mapa.c"
NM="$PS2DEV/ee/bin/mips64r5900el-ps2-elf-nm"
mkdir -p "$B"
r=0
python3 "$AQUI/ps2/ferramentas/trapacas_mapa.py" . "$MAPA" || r=$?
[ "$r" = 0 ] || [ "$r" = 10 ] || { echo "ERRO: trapacas_mapa.py"; exit 1; }

# tradução: confere a tabela antes (letra sem lugar na fonte vira erro aqui,
# não um ★ no jogo)
if [ "${TRADUCAO:-0}" = 1 ]; then
    python3 "$AQUI/ferramentas/traducao/conferir.py" || { echo "ERRO: ps2/traducao/pt-br/textos.tsv (ver acima)"; exit 1; }
    python3 "$AQUI/ferramentas/traducao/cenas.py" gera "$B/cenas_pt" || { echo "ERRO: falas das cenas (ver acima)"; exit 1; }
    python3 "$AQUI/ferramentas/traducao/imagens.py" gera "$B/cenas_pt" || { echo "ERRO: imagens com texto (ver acima)"; exit 1; }
fi

cmake -B "$B" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$PS2SDK/ps2dev.cmake" \
    -DPSYZ_PS2_DIR="$AQUI/ps2" \
    -DENABLE_ASAN=OFF \
    -DPS2_CFLAGS_EXTRA="$CFLAGS_PS2" \
    -DPS2_LOG="$([ "${LOG:-0}" = 1 ] && echo ON || echo OFF)" \
    -DPS2_FORCAR_IOP="$([ "${FORCAR_IOP:-0}" = 1 ] && echo ON || echo OFF)" \
    -DPS2_VERSAO="$VERSAO" \
    -DPS2_CARTAO_TESTE="$([ -n "${SAVE:-}" ] && echo ON || echo OFF)" \
    -DPS2_TESTE_VIDEO="${KIT_TESTE_VIDEO:-}" \
    -DSOTN_TRADUCAO="$([ "${TRADUCAO:-0}" = 1 ] && echo "$AQUI/ps2/traducao/pt-br/textos.tsv")" \
    -DPS2_ESTAGIO="${ESTAGIO:-}"   # só o alvo psyz_ps2_os usa: trocar não recompila o jogo
cmake --build "$B" -j"$(nproc)" -- -k 0
# as variáveis das trapaças existem no ELF com o tamanho do PS1 (layout igual)
python3 "$AQUI/ps2/ferramentas/trapacas_mapa.py" . --conferir "$B/sotn" "$NM" ||
    { echo "ERRO: trapacas_mapa.py --conferir (ver acima)"; exit 1; }

# código recompilado: apelidos de símbolos do PS1 e funções C chamadas
# (ps2/ferramentas/recomp/conferir.py; falha = corrigir no apelidos.txt)
# (os overlays são as pastas que o recomp.py gerou; bo4 é todo C e não tem)
for rc in "$B"/recomp/*/rc_*.c; do
    o="$(basename "$(dirname "$rc")")"
    python3 "$AQUI/ps2/ferramentas/recomp/conferir.py" "$PS2DEV/ee/bin/mips64r5900el-ps2-elf-nm" \
        "$B/sotn" "$B/ps2_modulos/${o}_r.o" "$B/recomp/$o/rc_$o.c" > "$B/recomp/$o/conferir.txt" ||
        { grep -v "^ " "$B/recomp/$o/conferir.txt"; echo "ERRO: conferir.py $o (ver acima)"; exit 1; }
    grep "^PERTO FIM" "$B/recomp/$o/conferir.txt" | sed "s/^/$o: /" || true
done

# pasta de teste: o ELF e o disco no padrão dos ports (disk1.cue/.bin, links
# para o disco do usuário em ROM/ via disks/; nada do jogo é copiado)
T="$AQUI/ps2/teste"
mkdir -p "$T"
NOME=sotn.elf
[ "${LOG:-0}" = 1 ] && NOME=sotn_log.elf
cp "$B/sotn" "$T/$NOME"
# cartão de teste (ps2_cartao.c): só quando pedido; senão some, para o teste
# seguinte não usar um save velho sem saber
if [ -n "${SAVE:-}" ]; then
    cp -f "$SAVE" "$T/SOTN_TESTE.MCR"
    echo "cartão de teste: $SAVE"
else
    rm -f "$T/SOTN_TESTE.MCR"
fi
rm -f "$T/data"                       # antigo (etapas 2-3)
ln -sfn "$DECOMP/disks" "$T/disks"    # jeito antigo (e a pasta extraída, reserva)
ln -sfn "$DECOMP/disks/sotn.us.bin" "$T/disk1.bin"
ln -sfn "$DECOMP/disks/sotn.us (Track 2).bin" "$T/disk1_2.bin"
# o disco do decomp é link para ../../../../ROM: se a pasta mudar, o link
# quebra e o jogo cai calado na pasta extraída (de 27/11 a 04/12 a bancada e o
# PCSX2 rodaram assim, sem a imagem e sem a música do disco)
for f in "$T/disk1.bin" "$T/disk1_2.bin"; do
    [ -e "$f" ] || { echo "ERRO: $f não leva a um arquivo (link de $DECOMP/disks quebrado?)" >&2; exit 1; }
done
bash "$AQUI/ferramentas/cue_disk1.sh" "$DECOMP/disks/sotn.us.cue" > "$T/disk1.cue.novo" &&
    mv -f "$T/disk1.cue.novo" "$T/disk1.cue"
mips64r5900el-ps2-elf-size "$T/$NOME"
ls -la "$T/$NOME"
