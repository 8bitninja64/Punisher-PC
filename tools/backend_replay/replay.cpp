// Replay a recorded NV2A back-end stream (backend_stream.h) through one
// renderer and write the guest-visible colour surfaces for comparison.
//
//   backend_replay <stream> <output> [--per-draw FIRST LAST] [--hash]
//
// Built twice: REPLAY_GL (Linux, platform/linux/gl_renderer.cpp) and
// REPLAY_D3D11 (Windows, src/renderer/d3d11_renderer.cpp). The guest address
// space is a reserved 4 GiB range; 'M' records fill it, and the renderer reads
// and writes it exactly as in the game. nv2a_backend_decode_texture answers
// from the recorded decodes, keyed by the bytes the renderer is about to
// decode; a miss (the bytes differ from the recording, e.g. a render target
// read back with different pixels) falls back to a plain 32/16-bit decoder
// and is counted.
//
// Output: records {u32 kind (0 present, 1 draw, 2 clear), u32 index,
// u32 va, u32 pitch, u32 width, u32 rows, u32 bpp, u32 swizzled, u64 bytes,
// bytes}. At every present all known colour surfaces are written; with
// --per-draw, after every draw/clear in [FIRST, LAST] (stream order, counting
// draws and clears together) an execution sync runs and that draw's surface
// is written. --hash writes an 8-byte hash of each per-draw surface instead of
// its bytes (presents stay full), so a whole stream can be compared per draw.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#endif
#include "backend_stream.h"
using namespace backend_stream;

static uint8_t *guest_base;
static const Nv2aBackend *backend;
static void (*present_sync)(void), (*submit)(void), (*finish)(void);
static uint32_t (*zpass)(int);
static FILE *stream;
static std::unordered_map<uint64_t, long> decodes;
static unsigned long long decode_hits, decode_misses, decode_fallback_failures;

extern "C" {
ptrdiff_t xbox_GetMemoryOffset(void) { return reinterpret_cast<ptrdiff_t>(guest_base); }
void nv2a_backend_register_with_present_sync(const Nv2aBackend *b, void (*s)(void)) { backend = b; present_sync = s; }
void nv2a_backend_register(const Nv2aBackend *b) { backend = b; present_sync = nullptr; }
void nv2a_backend_register_execution_callbacks(void (*s)(void), void (*f)(void), uint32_t (*z)(int)) { submit = s; finish = f; zpass = z; }
void nv2a_backend_register_program_callback(int (*)(const Nv2aSurface *, const Nv2aBatch *, const Nv2aProgramBatch *)) {}
void nv2a_backend_register_compact_program_callback(int (*)(const Nv2aSurface *, const Nv2aBatch *, const Nv2aProgramBatch *)) {}
void nv2a_backend_register_fixed_callback(int (*)(const Nv2aSurface *, const Nv2aBatch *, const Nv2aFixedBatch *), uint32_t) {}
void nv2a_backend_register_fixed_shared(int) {}
void nv2a_fixed_retain(void *) {}
void nv2a_fixed_release(void *) {}
#ifdef REPLAY_D3D11
void *xbox_QueryContiguousAliases(void **, void **, size_t *) { return nullptr; }
void xbox_FramebufferWindowStart(void) {}
void xbox_SetContiguousHostIo(void (*)(void *, size_t, int)) {}
void xbox_SetContiguousHostAccess(void (*)(void *, size_t)) {}
void probe_renderer_init(void);
#else
int punisher_gl_renderer_init(void);
#endif
int nv2a_backend_decode_texture(const Nv2aTexture *t, uint32_t *out) {
    uint64_t key = decode_key(*t, guest_base);
    auto it = decodes.find(key);
    if (it != decodes.end()) {
        long resume = std::ftell(stream);
        std::fseek(stream, it->second, SEEK_SET);
        uint32_t header[2]; std::fread(header, 4, 2, stream);
        if (header[1] != t->width * t->height) { std::fprintf(stderr, "decode size mismatch\n"); std::exit(3); }
        std::fread(out, 4, header[1], stream);
        std::fseek(stream, resume, SEEK_SET);
        ++decode_hits; return int(header[0]);
    }
    ++decode_misses;
    // Plain formats only: what a colour surface sampled as a texture uses.
    bool swizzled = t->color == 5 || t->color == 6 || t->color == 7;
    bool linear = t->color == 0x11 || t->color == 0x12 || t->color == 0x1E;
    if (!swizzled && !linear) { ++decode_fallback_failures; return 0; }
    uint32_t bpp = (t->color == 5 || t->color == 0x11) ? 2 : 4;
    uint32_t mx = 0, my = 0; if (swizzled) xbox_swizzle_masks(t->width, t->height, &mx, &my);
    for (uint32_t y = 0; y < t->height; ++y) for (uint32_t x = 0; x < t->width; ++x) {
        size_t at = swizzled ? size_t(swizzle_deposit(x, mx) | swizzle_deposit(y, my)) * bpp : size_t(y) * t->pitch + size_t(x) * bpp;
        const uint8_t *p = guest_base + t->offset + at; uint32_t v;
        if (bpp == 4) { std::memcpy(&v, p, 4); if (t->color == 7 || t->color == 0x1E) v |= 0xFF000000u; }
        else { uint16_t c; std::memcpy(&c, p, 2);
            v = 0xFF000000u | (d3d8_expand_channel(c >> 11, 5) << 16) | (d3d8_expand_channel((c >> 5) & 63, 6) << 8) | d3d8_expand_channel(c & 31, 5); }
        out[size_t(y) * t->width + x] = v;
    }
    return 1;
}
}

static void reserve_guest() {
#ifdef _WIN32
    guest_base = static_cast<uint8_t *>(VirtualAlloc(nullptr, 0x100000000ull, MEM_RESERVE, PAGE_READWRITE));
#else
    void *p = mmap(nullptr, 0x100000000ull, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    guest_base = p == MAP_FAILED ? nullptr : static_cast<uint8_t *>(p);
#endif
    if (!guest_base) { std::fprintf(stderr, "cannot reserve guest space\n"); std::exit(2); }
}
static void commit(uint32_t va, size_t size) {
#ifdef _WIN32
    if (!VirtualAlloc(guest_base + va, size, MEM_COMMIT, PAGE_READWRITE)) { std::fprintf(stderr, "commit failed\n"); std::exit(2); }
#else
    (void)va; (void)size;
#endif
}

struct Known { Nv2aSurface surface{}; uint32_t rows = 0; };
static std::map<uint32_t, Known> surfaces;
static FILE *output;
static bool hash_draws;
static void note(const Nv2aSurface &s) {
    uint32_t rows = 0; surface_span(s, &rows);
    auto &k = surfaces[s.color_va];
    if (!k.rows || k.surface.pitch != s.pitch || k.surface.format != s.format) k.surface = s;
    if (rows > k.rows) k.rows = rows;
}
static void dump(uint32_t kind, uint32_t index, uint32_t va) {
    const Known &k = surfaces[va]; const Nv2aSurface &s = k.surface;
    uint32_t swz = ((s.format >> 8) & 15) == 2, width, rows = k.rows, pitch = s.pitch;
    if (swz) { width = 1u << ((s.format >> 16) & 15); rows = 1u << ((s.format >> 24) & 15); pitch = width * s.bytes_per_pixel; }
    else width = s.pitch / s.bytes_per_pixel;
    uint64_t bytes = uint64_t(pitch) * rows;
    uint32_t header[8] = {kind, index, va, pitch, width, rows, s.bytes_per_pixel, swz};
    std::fwrite(header, 4, 8, output);
    if (hash_draws && kind) {
        uint64_t eight = 8, h = hash_bytes(guest_base + va, size_t(bytes));
        std::fwrite(&eight, 8, 1, output); std::fwrite(&h, 8, 1, output);
        return;
    }
    std::fwrite(&bytes, 8, 1, output);
    std::fwrite(guest_base + va, 1, size_t(bytes), output);
}

int main(int argc, char **argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: %s <stream> <output> [--per-draw FIRST LAST]\n", argv[0]); return 2; }
    long first = -1, last = -1;
    for (int i = 3; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--per-draw") && i + 2 < argc) { first = std::atol(argv[i + 1]); last = std::atol(argv[i + 2]); i += 2; }
        else if (!std::strcmp(argv[i], "--hash")) hash_draws = true;
        else { std::fprintf(stderr, "unknown option %s\n", argv[i]); return 2; }
    }
    stream = std::fopen(argv[1], "rb"); output = std::fopen(argv[2], "wb");
    if (!stream || !output) { std::fprintf(stderr, "cannot open files\n"); return 2; }
    char magic[8]; if (std::fread(magic, 1, 8, stream) != 8 || std::memcmp(magic, kMagic, 8)) { std::fprintf(stderr, "not a stream\n"); return 2; }
    // Pass 1: index decodes.
    for (;;) {
        int type = std::fgetc(stream); uint32_t size;
        if (type == EOF || std::fread(&size, 4, 1, stream) != 1) break;
        long at = std::ftell(stream);
        if (type == 'T') { uint64_t key; std::fread(&key, 8, 1, stream); decodes.emplace(key, at + 8); }
        std::fseek(stream, at + long(size), SEEK_SET);
    }
    std::fseek(stream, 8, SEEK_SET);
    reserve_guest();
#ifdef REPLAY_D3D11
    _putenv_s("PUNISHER_RENDERER", "d3d11");
    probe_renderer_init();
#else
    setenv("PUNISHER_RENDERER", "gl", 1); setenv("RECOMP_PB_EXEC", "1", 1);
    punisher_gl_renderer_init();
#endif
    if (!backend) { std::fprintf(stderr, "renderer did not register\n"); return 2; }
    std::vector<uint8_t> payload;
    unsigned long long counts[256] = {}, zpass_mismatch = 0; long draw_index = 0; uint32_t present_index = 0;
    for (;;) {
        int type = std::fgetc(stream); uint32_t size;
        if (type == EOF || std::fread(&size, 4, 1, stream) != 1) break;
        ++counts[type & 255];
        if (type == 'T') { std::fseek(stream, long(size), SEEK_CUR); continue; }
        payload.resize(size);
        if (size && std::fread(payload.data(), 1, size, stream) != size) { std::fprintf(stderr, "truncated stream\n"); return 3; }
        switch (type) {
        case 'M': { uint32_t va; std::memcpy(&va, payload.data(), 4); commit(va, size - 4); std::memcpy(guest_base + va, payload.data() + 4, size - 4); break; }
        case 'C': {
            ClearRecord c; std::memcpy(&c, payload.data(), sizeof c); note(c.surface);
            backend->clear(&c.surface, &c.state, c.flags, c.argb, c.zstencil);
            if (draw_index >= first && draw_index <= last) { finish(); dump(2, uint32_t(draw_index), c.surface.color_va); }
            ++draw_index; break;
        }
        case 'D': {
            DrawHeader h; std::memcpy(&h, payload.data(), sizeof h); note(h.surface);
            Nv2aBatch b{}; b.vertices = reinterpret_cast<const Nv2aVertex *>(payload.data() + sizeof h); b.count = h.count;
            b.state = &h.state; b.combiner = (h.flags & 1) ? &h.combiner : nullptr; b.texture = (h.flags & 2) ? &h.texture : nullptr;
            b.textures = (h.flags & 4) ? h.textures : nullptr; b.clip_plane_mode = h.clip_plane_mode; b.fog_color = h.fog_color;
            backend->draw(&h.surface, &b);
            if (draw_index >= first && draw_index <= last) { finish(); dump(1, uint32_t(draw_index), h.surface.color_va); }
            ++draw_index; break;
        }
        case 'P': present_sync(); for (auto &k : surfaces) dump(0, present_index, k.first); ++present_index; break;
        case 'E': finish(); break;
        case 'U': submit(); break;
        case 'F': if (backend->flip) backend->flip(); break;
        case 'Z': { uint32_t z[2]; std::memcpy(z, payload.data(), 8); if (zpass(int(z[0])) != z[1]) ++zpass_mismatch; break; }
        default: std::fprintf(stderr, "unknown record %d\n", type); return 3;
        }
    }
    std::fclose(output);
    std::printf("records: M=%llu T=%llu C=%llu D=%llu P=%llu E=%llu U=%llu F=%llu Z=%llu\n", counts['M'], counts['T'], counts['C'], counts['D'],
        counts['P'], counts['E'], counts['U'], counts['F'], counts['Z']);
    std::printf("decodes: hits=%llu misses=%llu fallback_failures=%llu; zpass results differing from recording=%llu; surfaces=%zu\n",
        decode_hits, decode_misses, decode_fallback_failures, zpass_mismatch, surfaces.size());
    return 0;
}
