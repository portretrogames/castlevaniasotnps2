#!/usr/bin/env bash
# Comprime o ELF do jogo com o ps2-packer (lzma): ~17,7 MB -> ~3,7 MB, para o
# console carregar mais rápido do pendrive.
#
# Uso: bash ferramentas/ps2_comprimir.sh <entrada.elf> <saida.elf>
#
# Os stubs que vêm com o ps2-packer não servem para um ELF deste tamanho:
#   - 1d00 (0x1D00000): stub + 3,6 MB de dados passam dos 32 MB da RAM;
#   - 0088 (0x88000): na faixa da BIOS/EELOAD (0x82000), tela preta (até o
#     padtest fica preto com ele).
# Então este script compila o stub lzma do fonte do ps2-packer (commit fixo,
# já com a correção do zero-fill do .bss) em 0x1E00000, e os dados
# comprimidos vão logo acima do fim do jogo (-b). Precisa de rede só na 1ª vez
# (clone do ps2-packer para o cache).
#
# A releitura do .data dos overlays não acha os overlays no ELF comprimido:
# junto dele vai o ELF sem compressão como sotn_dados.elf (ps2_main.c).
set -euo pipefail

[ $# = 2 ] || { echo "uso: $0 <entrada.elf> <saida.elf>"; exit 1; }
ENTRADA="$(readlink -f "$1")"
SAIDA="$(readlink -m "$2")"
[ -f "$ENTRADA" ] || { echo "não existe: $1"; exit 1; }
[ -d "$SAIDA" ] && { echo "a saída tem de ser um arquivo, não pasta: $2"; exit 1; }
mkdir -p "$(dirname "$SAIDA")"

export PS2DEV="${PS2DEV:-$HOME/ps2dev/ps2dev}" PS2SDK="${PS2SDK:-$HOME/ps2dev/ps2dev/ps2sdk}"
export PATH="$PS2DEV/bin:$PS2DEV/ee/bin:$PATH"
command -v ps2-packer > /dev/null || { echo "ps2-packer não instalado"; exit 1; }

PACKER_COMMIT=d43ac51          # ps2-packer com dca7c50 (zero-fill do stub)
STUB_END=0x1E00000             # stub: acima dos dados, abaixo de 32 MB
# a pilha do stub (crt0 do ps2-packer: _stack = -1, 128 KB) fica no topo da RAM
RAM_FIM=$((0x2000000 - 0x20000))
# uma pasta por commit e endereço: mudou um dos dois, recompila sem mexer na outra
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/sotn_ps2/ps2-packer-$PACKER_COMMIT-$STUB_END"
STUB="$CACHE/stub/lzma-$STUB_END-stub"

mkdir -p "$(dirname "$CACHE")"
# uma compilação do stub por vez (dois pacotes ao mesmo tempo com o cache vazio)
exec 9> "$CACHE.lock"
flock 9
if [ ! -f "$STUB" ]; then
    echo "==> compilando o stub lzma em $STUB_END"
    FONTE=$(mktemp -d "$CACHE.XXXXXX")
    trap 'rm -rf "$FONTE"' EXIT
    git clone -q https://github.com/ps2dev/ps2-packer "$FONTE"
    git -C "$FONTE" checkout -q "$PACKER_COMMIT"
    make -s -C "$FONTE/stub" lzma-tag.stamp main.o lzma-stub.o > /dev/null
    (cd "$FONTE/stub" &&
        mips64r5900el-ps2-elf-gcc -nostartfiles ./crt0.s \
            -Wl,--defsym,_start_address=$STUB_END -o "lzma-$STUB_END-stub" \
            main.o lzma-stub.o ./lzma/lzma.a -T ./linkfile -L "$PS2SDK/ee/lib" \
            -lc_nano -lkernel -Wl,--defsym,_signature=0x414d5a4c)
    rm -rf "$CACHE"
    mv "$FONTE" "$CACHE"
    trap - EXIT
fi
flock -u 9

# segmentos PT_LOAD: "vaddr fim" (fim = vaddr + memsz), um por linha
carregaveis() {
    mips64r5900el-ps2-elf-readelf -lW "$1" | python3 -c '
import sys
for l in sys.stdin:
    c = l.split()
    if c and c[0] == "LOAD":
        print(int(c[2], 16), int(c[2], 16) + int(c[5], 16))'
}
# fim do jogo na memória (maior vaddr+memsz), alinhado a 64 KB
FIM=$(carregaveis "$ENTRADA" | sort -n -k2 | tail -1 | cut -d' ' -f2)
[ -n "$FIM" ] || { echo "sem PT_LOAD em $ENTRADA"; exit 1; }
BASE=$(( (FIM + 0xFFFF) & ~0xFFFF ))

TMPD=$(mktemp -d)
trap 'rm -rf "$TMPD"' EXIT
mips64r5900el-ps2-elf-strip -o "$TMPD/limpo.elf" "$ENTRADA"
# o ps2-packer acha os módulos (lzma-packer.so) na pasta atual
MODULOS="$(readlink -m "$(dirname "$(readlink -f "$(command -v ps2-packer)")")/../share/ps2-packer/module")"
[ -d "$MODULOS" ] || { echo "módulos do ps2-packer não encontrados em $MODULOS"; exit 1; }
(cd "$MODULOS" && ps2-packer -p lzma -b "$(printf '0x%X' $BASE)" -s "$STUB" \
    "$TMPD/limpo.elf" "$TMPD/saida.elf" > "$TMPD/packer.log" 2>&1) ||
    { cat "$TMPD/packer.log"; exit 1; }

# confere o layout: dados comprimidos entre o fim do jogo e o stub, stub < 32 MB
carregaveis "$TMPD/saida.elf" | python3 -c '
import sys
base, stub, ram = (int(x) for x in sys.argv[1:])
segs = [tuple(map(int, l.split())) for l in sys.stdin]
ruim = [] if sorted(i for i, _ in segs) == [base, stub] else ["layout não reconhecido: %r" % segs]
for i, f in segs:
    if i == stub and f > ram:
        ruim.append("stub encosta na pilha do topo da RAM")
    if i == base and f > stub:
        ruim.append("dados comprimidos encostam no stub")
if ruim:
    sys.exit("\n".join(ruim))' $BASE $((STUB_END)) $RAM_FIM ||
    { echo "ERRO: ELF comprimido não cabe (fim do jogo $(printf '0x%X' $FIM))"; exit 1; }

mv -fT -- "$TMPD/saida.elf" "$SAIDA"
printf '%s: %s -> %s bytes (dados em 0x%X, stub em %s)\n' "$(basename "$SAIDA")" \
    "$(stat -c %s "$TMPD/limpo.elf")" "$(stat -c %s "$SAIDA")" $BASE $STUB_END
