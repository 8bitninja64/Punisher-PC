// NV2A back-end callback stream: record a title's renderer input once, replay
// it through any back end (D3D11 on Windows, OpenGL on Linux) and compare the
// guest-visible output per draw. Project-authored; contains no game data
// (recordings themselves hold guest memory and stay under private/).
//
// File: "NV2AREC1", then records {uint8 type, uint32 bytes, payload}.
//   'M' u32 va, bytes            guest memory the CPU changed since last record
//   'T' u64 key, u32 ok, u32 n, n x u32 ARGB
//                                one nv2a_backend_decode_texture result, keyed by
//                                decode_key over the guest bytes it read
//   'C' Nv2aSurface, Nv2aRenderState, u32 flags, argb, zstencil
//   'D' Nv2aSurface, Nv2aRenderState, u32 flags(1 combiner, 2 texture,
//       4 textures), Nv2aCombiner, Nv2aTexture texture, Nv2aTexture[4],
//       u32 clip_plane_mode, fog_color, count, count x Nv2aVertex
//   'P' present sync   'E' execution finish   'U' submit   'F' flip
//   'Z' u32 reset, u32 recorded result
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
extern "C" {
#include "nv2a_backend.h"
}
#include "d3d8_swizzle.h"

namespace backend_stream {
static const char kMagic[8] = {'N','V','2','A','R','E','C','1'};

inline uint64_t hash_bytes(const void *data, size_t size, uint64_t h = 0x9E3779B97F4A7C15ull) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    while (size >= 8) {
        uint64_t w; std::memcpy(&w, p, 8);
        h = (h ^ w) * 0x100000001B3ull; h ^= h >> 29; p += 8; size -= 8;
    }
    while (size--) { h = (h ^ *p++) * 0x100000001B3ull; }
    return h ^ (h >> 31);
}
inline uint32_t bytes_per_texel(uint32_t f) {
    switch (f) {
    case 0: case 1: case 0xB: case 0x13: case 0x19: case 0x1F: return 1;
    case 2: case 3: case 4: case 5: case 0x10: case 0x11: case 0x1C: case 0x1D: case 0x24: case 0x25: return 2;
    default: return 4;
    }
}
inline bool normalized(uint32_t f) { return d3d8_format_is_swizzled(f) || d3d8_format_dxt_block_bytes(f); }
// Same sizes as the renderers' face_stride/base_size.
inline size_t face_stride(const Nv2aTexture &t) {
    size_t total = 0; uint32_t block = d3d8_format_dxt_block_bytes(t.color);
    if (!normalized(t.color)) return (size_t(t.pitch) * t.height + 127) & ~size_t(127);
    for (uint32_t n = 0; n < (t.levels > 1 ? t.levels : 1); ++n) {
        uint32_t w = t.width >> n, h = t.height >> n; if (!w) w = 1; if (!h) h = 1;
        total += block ? size_t((w + 3) / 4) * ((h + 3) / 4) * block : size_t(w) * h * bytes_per_texel(t.color);
    }
    return (total + 127) & ~size_t(127);
}
inline size_t base_size(const Nv2aTexture &t) {
    uint32_t block = d3d8_format_dxt_block_bytes(t.color);
    if (block) return size_t((t.width + 3) / 4) * ((t.height + 3) / 4) * block;
    return normalized(t.color) ? size_t(t.width) * t.height * bytes_per_texel(t.color) : size_t(t.pitch) * t.height;
}
inline size_t texture_span(const Nv2aTexture &t) { return t.cube ? face_stride(t) * 6 : base_size(t); }
// Key of one decode call: the descriptor exactly as passed, the level-0
// bytes of that face and, for paletted textures, the palette.
inline uint64_t decode_key(const Nv2aTexture &face, const uint8_t *memory) {
    uint64_t h = hash_bytes(&face, sizeof face);
    h = hash_bytes(memory + face.offset, base_size(face), h);
    if (face.color == 0xB && face.palette) h = hash_bytes(memory + face.palette, 1024, h);
    return h;
}
// Colour surface extent as the renderers size it (bytes from color_va).
inline size_t surface_span(const Nv2aSurface &s, uint32_t *rows = nullptr) {
    if (((s.format >> 8) & 15) == 2) {
        uint32_t w = 1u << ((s.format >> 16) & 15), h = 1u << ((s.format >> 24) & 15);
        if (rows) *rows = h;
        return size_t(w) * h * s.bytes_per_pixel;
    }
    uint32_t h = s.clip_y + s.height; if (s.clear_y + s.clear_height > h) h = s.clear_y + s.clear_height;
    if (rows) *rows = h;
    return size_t(s.pitch) * h;
}
struct DrawHeader {
    Nv2aSurface surface; Nv2aRenderState state; uint32_t flags;
    Nv2aCombiner combiner; Nv2aTexture texture; Nv2aTexture textures[4];
    uint32_t clip_plane_mode, fog_color, count;
};
struct ClearRecord { Nv2aSurface surface; Nv2aRenderState state; uint32_t flags, argb, zstencil; };
} // namespace backend_stream
