#!/bin/bash
# Linux D3D11 renderer dependencies (docs/LINUX_DXVK.md), pinned and checksummed,
# the same versions the Tenchu Z recomp's Linux build uses:
#   vkd3d 1.19 (vkd3d-shader: D3DCompile for the renderer's HLSL), with
#     platform/linux/patches/vkd3d-clipdistance.patch (from the Tenchu Z recomp),
#   DXVK 3.1.1 native (Direct3D 11 / DXGI on Vulkan) with the SDL2 window
#     integration, since this build's window is SDL2.
# Installs into $PUNISHER_DXVK_DIR (default build/linux-deps); sources and build
# trees go to $PUNISHER_DEPS_WORK (default ~/punisher-deps: a Windows drive under
# WSL is slow). Needs gcc/clang, meson, ninja, glslang, pkg-config, SDL2 and the
# Vulkan development headers.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
DEPS="${PUNISHER_DXVK_DIR:-$ROOT/build/linux-deps}"
WORK="${PUNISHER_DEPS_WORK:-$HOME/punisher-deps}"
JOBS="$(nproc)"
mkdir -p "$DEPS" "$WORK/src"

fetch() {  # url file sha256
  local file="$WORK/src/$2"
  [ -f "$file" ] || { curl -fsSL "$1" -o "$file.part" && mv "$file.part" "$file"; }
  echo "$3  $file" | sha256sum -c --quiet - || { echo "checksum mismatch: $file" >&2; exit 1; }
}

if [ ! -f "$DEPS/vkd3d/lib/libvkd3d-shader.so.1" ]; then
  fetch https://dl.winehq.org/vkd3d/source/vkd3d-1.19.tar.xz vkd3d-1.19.tar.xz \
    034613605baab8ba84674f8d272cf22b5e86bc6bc03fc5728ef9bce07308baa6
  fetch https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.3.290.tar.gz \
    Vulkan-Headers-1.3.290.tar.gz f38a653bf93cab7a2a229a53d2d53b1cba9a2819e4c0a7de13c54085bde9bcf5
  fetch https://github.com/KhronosGroup/SPIRV-Headers/archive/refs/tags/vulkan-sdk-1.3.290.0.tar.gz \
    SPIRV-Headers-1.3.290.0.tar.gz 1b9ff8a33e07814671dee61fe246c67ccbcfc9be6581f229e251784499700e24
  rm -rf "$WORK/Vulkan-Headers-1.3.290" "$WORK/SPIRV-Headers-vulkan-sdk-1.3.290.0" "$WORK/vkd3d-1.19"
  tar xf "$WORK/src/Vulkan-Headers-1.3.290.tar.gz" -C "$WORK"
  tar xf "$WORK/src/SPIRV-Headers-1.3.290.0.tar.gz" -C "$WORK"
  tar xf "$WORK/src/vkd3d-1.19.tar.xz" -C "$WORK"
  (cd "$WORK/vkd3d-1.19" && patch -p1 < "$ROOT/platform/linux/patches/vkd3d-clipdistance.patch" &&
   ./configure --prefix="$DEPS/vkd3d" --libdir="$DEPS/vkd3d/lib" --disable-tests --disable-demos \
     CPPFLAGS="-I$WORK/Vulkan-Headers-1.3.290/include -I$WORK/SPIRV-Headers-vulkan-sdk-1.3.290.0/include" >/dev/null &&
   make -j"$JOBS" >/dev/null && make install >/dev/null)
  cp "$WORK/vkd3d-1.19/COPYING" "$DEPS/vkd3d/COPYING"
fi

if [ ! -f "$DEPS/dxvk/lib/libdxvk_d3d11.so.0" ]; then
  if [ ! -d "$WORK/dxvk-src" ]; then
    git clone -q --depth 1 --branch v3.1.1 --recurse-submodules --shallow-submodules \
      https://github.com/doitsujin/dxvk.git "$WORK/dxvk-src"
  fi
  [ "$(git -C "$WORK/dxvk-src" rev-parse HEAD)" = b1a1c99ab52b687cf950d62c88bc2fa316b41663 ] ||
    { echo "unexpected DXVK commit" >&2; exit 1; }
  (cd "$WORK/dxvk-src" && rm -rf build-native &&
   meson setup build-native --buildtype=release --prefix="$DEPS/dxvk" --libdir=lib \
     -Dnative_sdl2=enabled -Dnative_sdl3=disabled -Dnative_glfw=disabled >/dev/null &&
   ninja -C build-native >/dev/null && ninja -C build-native install >/dev/null)
  cp "$WORK/dxvk-src/LICENSE" "$DEPS/dxvk/LICENSE"
fi
echo "Linux D3D11 renderer dependencies ready in $DEPS"
