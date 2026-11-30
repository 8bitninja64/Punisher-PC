// Records the NV2A back-end callback stream (tools/backend_replay/backend_stream.h)
// while forwarding every call to the real back end, so the same frames can be
// replayed offline through the OpenGL and the D3D11 renderers and compared.
//
//   PUNISHER_BACKEND_RECORD=<file>          output (private/ only, holds guest data)
//   PUNISHER_BACKEND_RECORD_TRIGGER=<file>  record while this file exists; starts
//                                           at a flip (all targets read back)
//   PUNISHER_BACKEND_RECORD_FLIPS=<n>       stop after n flips (default 4)
//
// Guest bytes are emitted page-wise when they differ from the recorder's own
// shadow, so only CPU-side changes reach the file; bytes the renderer writes
// back (syncs, readbacks inside a draw) are folded into the shadow afterwards.
#include <unistd.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "backend_stream.h"
extern "C" ptrdiff_t xbox_GetMemoryOffset(void);

namespace {
using namespace backend_stream;
const Nv2aBackend *inner;
void (*inner_present)(void), (*inner_submit)(void), (*inner_finish)(void);
uint32_t (*inner_zpass)(int);
FILE *out;
const char *path, *trigger;
unsigned flip_limit = 4, flips = 0;
bool finished;
std::unordered_map<uint32_t, std::unique_ptr<std::array<uint8_t, 4096>>> shadow;
std::unordered_set<uint64_t> decoded;
struct Surface { Nv2aSurface surface{}; uint32_t rows = 0; };
std::map<uint32_t, Surface> targets;
unsigned long long bytes_written, records;

uint8_t *memory() { return reinterpret_cast<uint8_t *>(xbox_GetMemoryOffset()); }
void write_record(char type, const void *a, uint32_t na, const void *b = nullptr, uint32_t nb = 0, const void *c = nullptr, uint32_t nc = 0) {
    uint32_t total = na + nb + nc;
    std::fputc(type, out); std::fwrite(&total, 4, 1, out);
    if (na) std::fwrite(a, 1, na, out);
    if (nb) std::fwrite(b, 1, nb, out);
    if (nc) std::fwrite(c, 1, nc, out);
    bytes_written += 5 + total; ++records;
}
// Emit changed (or never seen) pages of [va, va+size) and update the shadow.
void emit_range(uint32_t va, size_t size) {
    if (!size) return;
    uint64_t end = uint64_t(va) + size;
    uint32_t run_start = 0; std::vector<uint8_t> run;
    auto close_run = [&]() { if (!run.empty()) { write_record('M', &run_start, 4, run.data(), uint32_t(run.size())); run.clear(); } };
    for (uint64_t page = va & ~0xFFFull; page < end; page += 4096) {
        const uint8_t *live = memory() + page;
        auto &slot = shadow[uint32_t(page)];
        bool changed = !slot || std::memcmp(slot->data(), live, 4096);
        if (changed) {
            if (!slot) slot.reset(new std::array<uint8_t, 4096>);
            std::memcpy(slot->data(), live, 4096);
            if (run.empty()) run_start = uint32_t(page);
            run.insert(run.end(), live, live + 4096);
        } else close_run();
    }
    close_run();
}
void refresh_range(uint32_t va, size_t size) {
    uint64_t end = uint64_t(va) + size;
    for (uint64_t page = va & ~0xFFFull; page < end; page += 4096) {
        auto &slot = shadow[uint32_t(page)];
        if (!slot) slot.reset(new std::array<uint8_t, 4096>);
        std::memcpy(slot->data(), memory() + page, 4096);
    }
}
size_t target_span(uint32_t va) {
    auto it = targets.find(va);
    if (it == targets.end()) return 0;
    const Nv2aSurface &s = it->second.surface;
    if (((s.format >> 8) & 15) == 2) return surface_span(s);
    return size_t(s.pitch) * it->second.rows;
}
// Returns true when the colour surface layout changed (the renderer may read
// the old target back during this call).
bool note_surface(const Nv2aSurface &s) {
    uint32_t rows = 0; surface_span(s, &rows);
    auto &t = targets[s.color_va];
    bool changed = t.rows && (t.surface.pitch != s.pitch || t.surface.format != s.format || t.surface.bytes_per_pixel != s.bytes_per_pixel);
    if (!t.rows || changed) t.surface = s;
    if (rows > t.rows) t.rows = rows;
    return changed;
}
void emit_decodes(const Nv2aTexture &t) {
    size_t stride = face_stride(t); unsigned faces = t.cube ? 6 : 1;
    for (unsigned face = 0; face < faces; ++face) {
        Nv2aTexture one = t; one.offset += uint32_t(stride * face); one.cube = 0;
        uint64_t key = decode_key(one, memory());
        if (!decoded.insert(key).second) continue;
        std::vector<uint32_t> argb(size_t(one.width) * one.height);
        uint32_t header[2] = {uint32_t(nv2a_backend_decode_texture(&one, argb.data()) != 0), uint32_t(argb.size())};
        write_record('T', &key, 8, header, 8, argb.data(), uint32_t(argb.size() * 4));
    }
}
bool recording() { return out && !finished; }

void rec_clear(const Nv2aSurface *s, const Nv2aRenderState *r, uint32_t flags, uint32_t argb, uint32_t z) {
    if (!recording()) { inner->clear(s, r, flags, argb, z); return; }
    bool changed = note_surface(*s);
    emit_range(s->color_va, target_span(s->color_va));
    ClearRecord c{*s, *r, flags, argb, z};
    write_record('C', &c, sizeof c);
    inner->clear(s, r, flags, argb, z);
    if (changed) refresh_range(s->color_va, target_span(s->color_va));
}
void rec_draw(const Nv2aSurface *s, const Nv2aBatch *b) {
    if (!recording()) { inner->draw(s, b); return; }
    bool changed = note_surface(*s);
    emit_range(s->color_va, target_span(s->color_va));
    DrawHeader h{}; h.surface = *s; h.state = *b->state;
    if (b->combiner) { h.flags |= 1; h.combiner = *b->combiner; }
    if (b->texture) { h.flags |= 2; h.texture = *b->texture; }
    if (b->textures) { h.flags |= 4; std::memcpy(h.textures, b->textures, sizeof h.textures); }
    h.clip_plane_mode = b->clip_plane_mode; h.fog_color = b->fog_color; h.count = b->count;
    std::vector<Nv2aTexture> used, sourced;
    if (b->textures) { for (unsigned i = 0; i < 4; ++i) if (b->textures[i].valid) used.push_back(b->textures[i]); }
    else if (b->texture && b->texture->valid) used.push_back(*b->texture);
    for (const auto &t : used) {
        if (targets.count(t.offset)) { sourced.push_back(t); continue; }
        if (!t.width || !t.height || t.width > 4096 || t.height > 4096) continue;
        emit_range(t.offset, texture_span(t));
        if (t.color == 0xB && t.palette) emit_range(t.palette, 1024);
        emit_decodes(t);
    }
    write_record('D', &h, sizeof h, b->vertices, uint32_t(b->count * sizeof(Nv2aVertex)));
    inner->draw(s, b);
    // A sampled render target may have been read back into guest memory.
    for (const auto &t : sourced) {
        refresh_range(t.offset, target_span(t.offset));
        if (t.width && t.height && t.width <= 4096 && t.height <= 4096) emit_decodes(t);
    }
    if (changed) refresh_range(s->color_va, target_span(s->color_va));
}
void refresh_targets() { for (auto &t : targets) refresh_range(t.first, target_span(t.first)); }
void rec_present() {
    if (recording()) write_record('P', nullptr, 0);
    inner_present();
    if (recording()) refresh_targets();
}
void rec_finish() {
    if (recording()) write_record('E', nullptr, 0);
    inner_finish();
    if (recording()) refresh_targets();
}
void rec_submit() { if (recording()) write_record('U', nullptr, 0); inner_submit(); }
uint32_t rec_zpass(int reset) {
    uint32_t result = inner_zpass(reset);
    if (recording()) { uint32_t z[2] = {uint32_t(reset), result}; write_record('Z', z, 8); }
    return result;
}
void rec_flip() {
    if (recording()) {
        write_record('F', nullptr, 0);
        ++flips;
        if (flips >= flip_limit || (trigger && access(trigger, F_OK))) {
            std::fclose(out); out = nullptr; finished = true;
            std::fprintf(stderr, "[RECORD] %u flips, %llu records, %.1f MB -> %s\n", flips, records, bytes_written / 1048576.0, path);
        }
    } else if (!finished && (!trigger || !access(trigger, F_OK))) {
        out = std::fopen(path, "wb");
        if (!out) { std::fprintf(stderr, "[RECORD] cannot open %s\n", path); finished = true; }
        else { std::fwrite(kMagic, 1, 8, out); std::fprintf(stderr, "[RECORD] started -> %s\n", path); }
    }
    if (inner->flip) inner->flip();
}
const Nv2aBackend recorder{rec_clear, rec_draw, rec_flip};
} // namespace

// Called by the GL back end's registration. Returns 1 if the recorder took
// over registration (wrapping every callback), 0 if recording is off.
extern "C" int backend_recorder_install(const Nv2aBackend *backend, void (*present_sync)(void),
                                        void (*submit)(void), void (*finish)(void), uint32_t (*zpass)(int)) {
    path = std::getenv("PUNISHER_BACKEND_RECORD");
    if (!path || !*path) return 0;
    trigger = std::getenv("PUNISHER_BACKEND_RECORD_TRIGGER");
    if (const char *n = std::getenv("PUNISHER_BACKEND_RECORD_FLIPS")) flip_limit = unsigned(std::strtoul(n, nullptr, 10));
    if (!flip_limit) flip_limit = 1;
    inner = backend; inner_present = present_sync; inner_submit = submit; inner_finish = finish; inner_zpass = zpass;
    nv2a_backend_register_with_present_sync(&recorder, rec_present);
    nv2a_backend_register_execution_callbacks(rec_submit, rec_finish, rec_zpass);
    std::fprintf(stderr, "[RECORD] armed: %s (%u flips%s)\n", path, flip_limit, trigger ? ", on trigger" : "");
    return 1;
}
