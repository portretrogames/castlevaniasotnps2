#!/usr/bin/env bash
# Compila a versão PC (Linux) do sotn-decomp com o disco do usuário.
# É a "base que funciona" do port: o que roda aqui é o que o backend PS2 tem de igualar.
#
# Uso (de qualquer pasta):
#   bash ferramentas/pc_compilar.sh          # com janela (precisa dos pacotes abaixo)
#   bash ferramentas/pc_compilar.sh console  # sem janela (SDL sem X11/Wayland)
#   bash ferramentas/pc_compilar.sh rodar    # abre o jogo (depois de compilar)
#
# Pacotes para a janela e o som (uma vez, pede a senha):
#   sudo apt install libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev \
#     libxss-dev libxtst-dev libwayland-dev libxkbcommon-dev libegl-dev libdecor-0-dev \
#     libpulse-dev libpipewire-0.3-dev libasound2-dev libudev-dev libdrm-dev libgbm-dev
# Go (~/.local/go) e Rust (~/.cargo, rustup sem sudo) já estão instalados (21/11/2026).
set -euo pipefail

AQUI="$(cd "$(dirname "$0")/.." && pwd)"            # Codigo/
RAIZ="$(cd "$AQUI/.." && pwd)"                       # pasta do projeto
DECOMP="$AQUI/referencia/sotn-decomp"
ROM="$RAIZ/ROM"
export PATH="$HOME/.local/go/bin:$HOME/.cargo/bin:$PATH"

cd "$DECOMP"

if [ "${1:-}" = rodar ]; then
    exec ./build/pc/sotn --disk disks/sotn.us.cue "${@:2}"
fi

# 1. Disco: a decomp quer disks/sotn.us.cue. Links para ROM/ (nada é copiado).
mkdir -p disks
ln -sf "$ROM/Castlevania - Symphony of the Night (USA) (Track 1).bin" disks/sotn.us.bin
ln -sf "$ROM/Castlevania - Symphony of the Night (USA) (Track 2).bin" "disks/sotn.us (Track 2).bin"
sed 's/Castlevania - Symphony of the Night (USA) (Track 1).bin/sotn.us.bin/;
     s/Castlevania - Symphony of the Night (USA) (Track 2).bin/sotn.us (Track 2).bin/' \
    "$ROM/Castlevania - Symphony of the Night (USA).cue" > disks/sotn.us.cue

# 2. Submódulos, ferramentas e arquivos do disco.
git submodule update --init --depth 1 --recursive
[ -x bin/sotn-disk ] || make bin/sotn-disk
[ -d disks/us ] || make extract_disk
cargo build --release --manifest-path tools/sotn_str/Cargo.toml
make extract -j"$(nproc)"
go build -C tools/sotn-assets -o ../../bin/sotn-assets .
bin/sotn-assets build-assets config/assets.us.yaml   # gera src/*/gen (o cmake precisa)

# 3. CMake + ninja.
EXTRA=()
[ "${1:-}" = console ] && EXTRA+=(-DSDL_UNIX_CONSOLE_BUILD=ON)
cmake -B build/pc -G Ninja -DCMAKE_BUILD_TYPE=Debug "${EXTRA[@]}"
cmake --build build/pc -j"$(nproc)"
ls -la build/pc/sotn
