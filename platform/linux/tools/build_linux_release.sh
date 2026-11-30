#!/bin/sh
# Builds the Linux release runtime for the widest range of distributions: run it in an Ubuntu
# 22.04 (glibc 2.35) container, as the Tenchu Z and NFL Blitz 2003 ports do. SDL2 2.32.10 (the
# Windows pin), vkd3d-shader and DXVK-native are built from pinned sources and ship next to the
# runtime; the player's system provides glibc, libstdc++ and the Vulkan loader. No game code:
# the module is compiled from the player's disc on the first start (scripts/make_module.py).
#
#   podman run --rm -v <repo>:/src:ro -v <build dir>:/build ubuntu:22.04 sh /src/platform/linux/tools/build_linux_release.sh
#
# The source is the committed HEAD (git archive) plus the pinned external/ trees with the patch
# stack applied, so nothing under private/ is seen. Output: /build/runtime/punisher_linux,
# /build/deps (DXVK, vkd3d, SDL2), /build/runtime/audio/punisher_gp_jit.so.
# Then: scripts/package_release_linux.sh <build dir>.
set -e
SRC=${SRC:-/src}
B=${BUILD:-/build}
export DEBIAN_FRONTEND=noninteractive
if [ -z "$PUNISHER_SKIP_APT" ]; then
  apt-get update -qq
  apt-get install -y -qq --no-install-recommends git curl ca-certificates xz-utils patch pkg-config \
    gcc-12 g++-12 make ninja-build python3 python3-pip glslang-tools libvulkan-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxinerama-dev \
    libwayland-dev libxkbcommon-dev wayland-protocols libdecor-0-dev libegl-dev libgles-dev \
    libpulse-dev libasound2-dev libdbus-1-dev libudev-dev libibus-1.0-dev \
    libepoxy-dev libssl-dev bison flex libjson-perl >/dev/null
  python3 -m pip install -q 'cmake==3.31.6' 'meson==1.7.0'
fi
export CC=gcc-12 CXX=g++-12
git config --global --add safe.directory '*'

# The committed sources plus the pinned, patched dependency trees.
W=$B/src
rm -rf "$W" && mkdir -p "$W"
git -C "$SRC" archive HEAD | tar -x -C "$W"
mkdir -p "$W/external"
for d in xboxrecomp XboxXBERecomp imgui; do
  tar -C "$SRC/external" --exclude=.git -cf - "$d" | tar -C "$W/external" -xf -
done
# The DSP donor keeps its git metadata: its pinned commit and clean state are checked.
tar -C "$SRC/external" -cf - xemu-reference | tar -C "$W/external" -xf -
if [ -e "$W/private" ]; then echo "private/ must not reach the release build" >&2; exit 1; fi

# SDL2 2.32.10, as on Windows (third_party/controllers/provenance.json).
D=$B/deps
if [ ! -f "$D/sdl2/lib/libSDL2-2.0.so.0" ]; then
  mkdir -p "$B/deps-work" && cd "$B/deps-work"
  [ -f SDL2-2.32.10.tar.gz ] || curl -fsSL -o SDL2-2.32.10.tar.gz \
    https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz
  rm -rf SDL2-2.32.10 && tar xzf SDL2-2.32.10.tar.gz
  cmake -S SDL2-2.32.10 -B sdl-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$D/sdl2" \
    -DCMAKE_INSTALL_LIBDIR=lib -DSDL_STATIC=OFF -DSDL_TEST=OFF >/dev/null
  cmake --build sdl-build >/dev/null && cmake --install sdl-build >/dev/null
fi
export PKG_CONFIG_PATH="$D/sdl2/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"

# vkd3d-shader and DXVK-native (pinned and checksummed by setup_dxvk_deps.sh).
PUNISHER_DXVK_DIR="$D" PUNISHER_DEPS_WORK="$B/deps-work" bash "$W/platform/linux/tools/setup_dxvk_deps.sh"

# The runtime (no generated code here, so the build is the runtime alone). Built inside the
# source copy: the DSP correction step keeps its output under the project's build/.
cmake -S "$W/platform/linux" -B "$W/build/linux" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DPUNISHER_GAME_MODULE=ON -DPUNISHER_DXVK_DIR="$D" -DCMAKE_PREFIX_PATH="$D/sdl2" -DCMAKE_BUILD_RPATH='$ORIGIN/lib' >/dev/null
cmake --build "$W/build/linux" --target punisher_linux
mkdir -p "$B/runtime/lib" && cp "$W/build/linux/punisher_linux" "$B/runtime/"
# Every library it resolves here, as built for glibc 2.35; the package keeps the non-system ones.
for lib in $(ldd "$B/runtime/punisher_linux" | awk '/=> \// {print $3}'); do cp -L "$lib" "$B/runtime/lib/"; done
# The GP-JIT audio library from the pinned dsp56300 release.
cd "$W" && python3 -c "
import sys; sys.path.insert(0, 'scripts')
from fetch_pinned import fetch; print(fetch('dsp56300-linux'))" > "$B/dsp_archive.txt"
python3 scripts/build_gp_jit_linux.py --archive "$(cat "$B/dsp_archive.txt")" --compiler gcc-12
mkdir -p "$B/runtime/audio" && cp build/linux/audio/punisher_gp_jit.so build/linux/audio/punisher_gp_jit.so.build.json "$B/runtime/audio/"
echo "built $B/runtime/punisher_linux"
