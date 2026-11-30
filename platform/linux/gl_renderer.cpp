// OpenGL 3.3+ NV2A render back end for the native Linux build (experimental).
//
// A port of the synchronous base path of src/renderer/d3d11_renderer.cpp:
// the executor's clear/draw/flip callbacks, present and execution sync, and
// the zpass counter. Same ownership model: a colour surface becomes GPU-owned
// after its guest bytes have been validated against a snapshot, and every
// sync reads dirty rectangles back into guest memory before the title can
// observe them. Same texture model: guest texels and palettes are compared on
// every draw and re-decoded through nv2a_backend_decode_texture on change.
//
// Not ported (Windows-only optimisations, all opt-in there): deferred
// readback with page protection, texture write tracking, resident vertex
// programs / fixed-function vertex shaders, program batching, geometry cache,
// RenderDoc and GPU timestamps. The executor therefore transforms vertices on
// the CPU and this back end rasterises, textures, combines and blends.
//
// The context is EGL (surfaceless when available) created lazily on the NV2A
// thread; nothing is presented here. present_sync writes the front surface
// into guest memory and the framework's SDL presenter shows it, exactly as on
// Windows with RECOMP_D3D_PRESENT=0.
//
// Coordinates: glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE) gives D3D's
// window origin, rasterisation orientation and depth range, so the vertex
// shader is the HLSL projection unchanged and texture row 0 is guest row 0.
#include <epoxy/egl.h>
#include <epoxy/gl.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
extern "C" {
#include "nv2a_backend.h"
ptrdiff_t xbox_GetMemoryOffset(void);
}
#include "d3d8_swizzle.h"
#include "surface_transfer.h"
#include "gl_shaders.h"
#include "gl_renderer.h"

namespace {
[[noreturn]] void stop(const char *reason, unsigned code = 0) {
    std::fprintf(stderr, "[GL STOP] %s (0x%08X)\n", reason, code);
    std::fflush(stderr); std::exit(94);
}
uint8_t *guest(uint32_t va) { return reinterpret_cast<uint8_t *>(xbox_GetMemoryOffset()) + va; }
void unpack(uint32_t c, float *v) {
    v[0] = float((c >> 16) & 255) / 255; v[1] = float((c >> 8) & 255) / 255;
    v[2] = float(c & 255) / 255; v[3] = float(c >> 24) / 255;
}
struct alignas(16) Constants {
    float viewport[4]; uint32_t control[4], stages[8][4];
    float factor0[8][4], factor1[8][4], final0[4], final1[4], texture_scale[4][4];
    uint32_t texture_flags[4]; float fog_color[4]; uint32_t tests[4], misc[4]; float clear_color[4];
    float bump_matrix[4][4];
};
static_assert(sizeof(Constants) == 656, "std140 constant layout");
static_assert(sizeof(Nv2aVertex) == 128, "Vertex input layout");

struct Target {
    Nv2aSurface surface{}; GLuint width = 0, height = 0; GLenum format = 0;
    GLuint texture = 0;                 // GL_TEXTURE_2D_ARRAY, one layer
    std::map<uint32_t, GLuint> fbos;    // keyed by zeta VA (0: none)
    std::vector<uint8_t> snapshot;
    bool dirty = false, host_validated = false;
    GLuint dirty_left = 0, dirty_top = 0, dirty_right = 0, dirty_bottom = 0;
};
struct Depth { GLuint width = 0, height = 0, renderbuffer = 0; };
struct SampledTexture {
    GLuint texture = 0; GLuint faces = 0;
    std::vector<uint8_t> raw, palette;
};
struct DrawState {
    Nv2aSurface surface{}; Nv2aRenderState state{}; Nv2aCombiner combiner{};
    Nv2aTexture textures[4]{}; uint32_t use_rc = 0, textured = 0, clip_plane = 0, fog = 0;
};
struct SamplerKey {
    GLint min, mag, wrap_u, wrap_v; float border[4];
    bool operator<(const SamplerKey &o) const { return std::memcmp(this, &o, sizeof *this) < 0; }
};

class Renderer {
    EGLDisplay display = EGL_NO_DISPLAY; EGLContext egl = EGL_NO_CONTEXT;
    GLuint program = 0, vao = 0, vbo = 0, ubo = 0, dummy = 0;
    std::map<uint32_t, Target> targets;
    std::map<uint32_t, Depth> depths;
    std::map<std::string, SampledTexture> textures;
    std::map<SamplerKey, GLuint> samplers;
    std::vector<GLuint> occlusion;
    uint64_t zpass_total = 0;
    DrawState pending{};
    std::vector<Nv2aVertex> queued;
    GLuint pending_views[4]{}; GLuint pending_samplers[4]{};
    Target *pending_target = nullptr;
    std::vector<uint8_t> scratch;
    bool check_errors = std::getenv("PUNISHER_GL_CHECK") != nullptr;
    bool profile = std::getenv("RECOMP_GPU_PROFILE") != nullptr;
    struct Counters { uint64_t draws = 0, flushes = 0, uploads = 0, syncs = 0, readbacks = 0, readback_bytes = 0, texture_bytes = 0;
        double draw_ms = 0, flush_ms = 0, sync_ms = 0, readback_ms = 0, texture_ms = 0, target_ms = 0; } counts;
    struct Timer {
        double &total; bool on; std::chrono::steady_clock::time_point start;
        Timer(double &t, bool enabled) : total(t), on(enabled) { if (on) start = std::chrono::steady_clock::now(); }
        ~Timer() { if (on) total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); }
    };
    std::chrono::steady_clock::time_point report_time = std::chrono::steady_clock::now();

    void gl_check(const char *where) {
        if (!check_errors) return;
        GLenum e = glGetError();
        if (e != GL_NO_ERROR) stop(where, e);
    }
    template<class T> static std::string key(const T &value) {
        return std::string(reinterpret_cast<const char *>(&value), sizeof value);
    }
    static GLuint bytes_per_texel(uint32_t f) {
        switch (f) {
        case 0: case 1: case 0xB: case 0x13: case 0x19: case 0x1F: return 1;
        case 2: case 3: case 4: case 5: case 0x10: case 0x11: case 0x1C: case 0x1D: case 0x24: case 0x25: return 2;
        default: return 4;
        }
    }
    static bool normalized(uint32_t f) { return d3d8_format_is_swizzled(f) || d3d8_format_dxt_block_bytes(f); }
    static size_t face_stride(const Nv2aTexture &t) {
        size_t total = 0; GLuint block = d3d8_format_dxt_block_bytes(t.color);
        if (!normalized(t.color)) return (size_t(t.pitch) * t.height + 127) & ~size_t(127);
        for (GLuint n = 0; n < std::max(1u, t.levels); ++n) {
            GLuint w = std::max(1u, t.width >> n), h = std::max(1u, t.height >> n);
            total += block ? size_t((w + 3) / 4) * ((h + 3) / 4) * block : size_t(w) * h * bytes_per_texel(t.color);
        }
        return (total + 127) & ~size_t(127);
    }
    static size_t base_size(const Nv2aTexture &t) {
        GLuint block = d3d8_format_dxt_block_bytes(t.color);
        if (block) return size_t((t.width + 3) / 4) * ((t.height + 3) / 4) * block;
        return normalized(t.color) ? size_t(t.width) * t.height * bytes_per_texel(t.color) : size_t(t.pitch) * t.height;
    }
    static GLenum compare(uint32_t f) {
        if (f < 0x200 || f > 0x207) stop("unknown depth/stencil comparison", f);
        return GLenum(f); // NV2A uses GL_NEVER..GL_ALWAYS
    }
    static GLenum stencil(uint32_t op) {
        switch (op) {
        case 0x1E00: case 0: case 0x1E01: case 0x1E02: case 0x1E03: case 0x150A: case 0x8507: case 0x8508: return GLenum(op);
        default: stop("unknown stencil operation", op);
        }
    }
    static GLenum factor(uint32_t f) {
        switch (f) {
        case 0: case 1: case 0x300: case 0x301: case 0x302: case 0x303: case 0x304: case 0x305:
        case 0x306: case 0x307: case 0x308: case 0x8001: case 0x8002: case 0x8003: case 0x8004: return GLenum(f);
        default: stop("unknown blend factor", f);
        }
    }
    static GLenum equation(uint32_t e) {
        switch (e) {
        case 0x8006: case 0x800A: case 0x800B: case 0x8007: case 0x8008: return GLenum(e);
        default: stop("unknown blend equation", e);
        }
    }
    static bool swizzled_surface(const Nv2aSurface &s) { return ((s.format >> 8) & 15) == 2; }
    static void pixel_format(GLuint bpp, GLenum &format, GLenum &type) {
        if (bpp == 2) { format = GL_RGB; type = GL_UNSIGNED_SHORT_5_6_5; }
        else { format = GL_BGRA; type = GL_UNSIGNED_INT_8_8_8_8_REV; }
    }

    void upload_target(Target &t) {
        const auto &s = t.surface; GLuint bpp = s.bytes_per_pixel;
        scratch.resize(size_t(t.width) * t.height * bpp);
        bool swz = swizzled_surface(s);
        if (!swz) {
            for (GLuint y = 0; y < t.height; ++y) std::memcpy(scratch.data() + size_t(y) * t.width * bpp, guest(s.color_va) + size_t(y) * s.pitch, size_t(t.width) * bpp);
        } else if (bpp == 4) transfer_swizzled<4, false>(scratch.data(), guest(s.color_va), t.width, t.height, size_t(t.width) * 4);
        else transfer_swizzled<2, false>(scratch.data(), guest(s.color_va), t.width, t.height, size_t(t.width) * 2);
        GLenum format, type; pixel_format(bpp, format, type);
        glBindTexture(GL_TEXTURE_2D_ARRAY, t.texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, t.width, t.height, 1, format, type, scratch.data());
        size_t span = swz ? scratch.size() : size_t(s.pitch) * t.height;
        t.snapshot.assign(guest(s.color_va), guest(s.color_va) + span); t.host_validated = true;
        gl_check("upload target");
    }
    GLuint fbo(Target &t, uint32_t zeta, Depth *z) {
        GLuint &f = t.fbos[z ? zeta : 0];
        if (!f) {
            glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f);
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t.texture, 0, 0);
            if (z) glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, z->renderbuffer);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) stop("incomplete framebuffer");
        }
        return f;
    }
    void readback(Target &t) {
        if (!t.dirty) return;
        ++counts.readbacks; Timer timing(counts.readback_ms, profile);
        GLuint left = t.dirty_left, top = t.dirty_top, right = t.dirty_right, bottom = t.dirty_bottom;
        GLuint bpp = t.surface.bytes_per_pixel; bool swz = swizzled_surface(t.surface);
        GLenum format, type; pixel_format(bpp, format, type);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo(t, 0, nullptr));
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        uint8_t *memory = guest(t.surface.color_va);
        if (!swz) {
            // Read straight into guest memory with the guest pitch.
            if (t.surface.pitch % bpp) stop("unaligned colour pitch");
            glPixelStorei(GL_PACK_ROW_LENGTH, GLint(t.surface.pitch / bpp));
            glReadPixels(GLint(left), GLint(top), GLsizei(right - left), GLsizei(bottom - top), format, type,
                         memory + size_t(top) * t.surface.pitch + size_t(left) * bpp);
            glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        } else {
            scratch.resize(size_t(t.width) * t.height * bpp);
            glPixelStorei(GL_PACK_ROW_LENGTH, GLint(t.width));
            glReadPixels(GLint(left), GLint(top), GLsizei(right - left), GLsizei(bottom - top), format, type,
                         scratch.data() + (size_t(top) * t.width + left) * bpp);
            glPixelStorei(GL_PACK_ROW_LENGTH, 0);
            if (bpp == 4) transfer_swizzled_region<4, true>(memory, scratch.data(), t.width, t.height, size_t(t.width) * 4, left, top, right, bottom);
            else transfer_swizzled_region<2, true>(memory, scratch.data(), t.width, t.height, size_t(t.width) * 2, left, top, right, bottom);
        }
        gl_check("readback");
        counts.readback_bytes += size_t(right - left) * (bottom - top) * bpp;
        size_t span = swz ? size_t(t.width) * t.height * bpp : size_t(t.surface.pitch) * t.height;
        if (swz || t.snapshot.size() != span) t.snapshot.assign(memory, memory + span);
        else {
            size_t bytes = size_t(right - left) * bpp;
            for (GLuint y = top; y < bottom; ++y) {
                size_t offset = size_t(y) * t.surface.pitch + left * bpp;
                std::memcpy(t.snapshot.data() + offset, memory + offset, bytes);
            }
        }
        t.dirty = false; t.host_validated = false;
    }
    void destroy(Target &t) {
        for (auto &f : t.fbos) glDeleteFramebuffers(1, &f.second);
        if (t.texture) glDeleteTextures(1, &t.texture);
        t = Target{};
    }
    Target &target(const Nv2aSurface &s) {
        Timer timing(counts.target_ms, profile);
        if ((s.bytes_per_pixel != 2 && s.bytes_per_pixel != 4) || !s.pitch) stop("invalid color surface");
        GLuint w = std::max(s.pitch / s.bytes_per_pixel, s.clip_x + s.width);
        GLuint h = std::max(s.clip_y + s.height, s.clear_y + s.clear_height);
        if (swizzled_surface(s)) { w = 1u << ((s.format >> 16) & 15); h = 1u << ((s.format >> 24) & 15); }
        if (!w || !h || w > 4096 || h > 4096) stop("surface dimensions out of range");
        if (!swizzled_surface(s) && w * s.bytes_per_pixel > s.pitch) stop("color pitch smaller than surface extent");
        GLenum format = s.bytes_per_pixel == 2 ? GL_RGB565 : GL_RGBA8;
        Target &t = targets[s.color_va];
        if (t.texture && (t.format != format || t.width != w || t.height < h || t.surface.pitch != s.pitch || ((t.surface.format ^ s.format) & 0xFFFF0F00))) {
            flush(); readback(t); destroy(t);
        }
        if (!t.texture) {
            t.surface = s; t.width = w; t.height = h; t.format = format;
            glGenTextures(1, &t.texture); glBindTexture(GL_TEXTURE_2D_ARRAY, t.texture);
            glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, format, GLsizei(w), GLsizei(h), 1);
            upload_target(t);
        }
        if (!t.host_validated) {
            // Legal guest CPU writes occur after GPU completion. Validate once
            // after that boundary, then retain GPU ownership until readback.
            bool changed = !t.snapshot.empty() && std::memcmp(t.snapshot.data(), guest(t.surface.color_va), t.snapshot.size());
            if (changed) upload_target(t);
            t.host_validated = true;
        }
        return t;
    }
    Depth *depth(const Nv2aRenderState &s, GLuint w, GLuint h) {
        if (!s.zeta_va) return nullptr;
        Depth &d = depths[s.zeta_va];
        if (d.renderbuffer && (d.width != w || d.height != h)) {
            for (auto &entry : targets) {
                auto it = entry.second.fbos.find(s.zeta_va);
                if (it != entry.second.fbos.end()) { glDeleteFramebuffers(1, &it->second); entry.second.fbos.erase(it); }
            }
            glDeleteRenderbuffers(1, &d.renderbuffer); d = Depth{};
        }
        if (!d.renderbuffer) {
            glGenRenderbuffers(1, &d.renderbuffer); glBindRenderbuffer(GL_RENDERBUFFER, d.renderbuffer);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, GLsizei(w), GLsizei(h));
            d.width = w; d.height = h;
            GLuint f; glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, d.renderbuffer);
            glDepthMask(GL_TRUE); glStencilMask(0xFF); glDisable(GL_SCISSOR_TEST);
            glClearDepth(1.0); glClearStencil(0); glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            glEnable(GL_SCISSOR_TEST); glDeleteFramebuffers(1, &f);
            gl_check("depth target");
        }
        return &d;
    }
    GLuint sampler(const Nv2aTexture &t) {
        SamplerKey k{}; GLuint min = (t.filter >> 16) & 255, mag = (t.filter >> 24) & 15;
        bool linear = mag == 2 || min == 2 || min == 4 || min == 6;
        k.min = k.mag = linear ? GL_LINEAR : GL_NEAREST;
        bool border = false;
        auto address = [&](uint32_t mode) -> GLint {
            switch (mode) {
            case 1: return GL_REPEAT; case 2: return GL_MIRRORED_REPEAT;
            case 4: if (t.border_color) { border = true; return GL_CLAMP_TO_BORDER; } return GL_CLAMP_TO_EDGE;
            default: return GL_CLAMP_TO_EDGE;
            }
        };
        k.wrap_u = address(t.addr_u); k.wrap_v = address(t.addr_v);
        if (border) { unpack(t.border, k.border); }  // D3D11 BorderColor is RGBA
        GLuint &state = samplers[k];
        if (!state) {
            glGenSamplers(1, &state);
            glSamplerParameteri(state, GL_TEXTURE_MIN_FILTER, k.min); glSamplerParameteri(state, GL_TEXTURE_MAG_FILTER, k.mag);
            glSamplerParameteri(state, GL_TEXTURE_WRAP_S, k.wrap_u); glSamplerParameteri(state, GL_TEXTURE_WRAP_T, k.wrap_v);
            glSamplerParameteri(state, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            glSamplerParameterfv(state, GL_TEXTURE_BORDER_COLOR, k.border);
        }
        return state;
    }
    GLuint sample(const Nv2aTexture &t, Target &destination) {
        if (!t.valid) return 0;
        Timer timing(counts.texture_ms, profile);
        auto rt = targets.find(t.offset);
        if (rt != targets.end()) {
            flush(); Target &source = rt->second;
            if (&source == &destination) stop("render-target feedback requires a snapshot path");
            bool compatible = (source.surface.bytes_per_pixel == 2 && (t.color == 5 || t.color == 0x11)) ||
                              (source.surface.bytes_per_pixel == 4 && (t.color == 6 || t.color == 0x12));
            if (compatible && source.width == t.width && source.height == t.height) {
                target(source.surface);
                return source.texture;
            }
            readback(source);
        }
        if (!t.width || !t.height || t.width > 4096 || t.height > 4096) stop("texture dimensions out of range");
        size_t stride = face_stride(t), size = t.cube ? stride * 6 : base_size(t);
        if (size > 64 * 1024 * 1024) stop("texture span out of range");
        SampledTexture &cached = textures[key(t)];
        bool palette = t.color == 0xB;
        if (palette && !t.palette) stop("paletted texture without palette");
        counts.texture_bytes += size;
        bool changed = cached.raw.size() != size || std::memcmp(cached.raw.data(), guest(t.offset), size) ||
            (palette && (cached.palette.size() != 1024 || std::memcmp(cached.palette.data(), guest(t.palette), 1024)));
        if (changed) {
            flush(); counts.uploads++; GLuint faces = t.cube ? 6 : 1;
            std::vector<uint32_t> decoded(size_t(t.width) * t.height * faces);
            for (GLuint face = 0; face < faces; ++face) {
                Nv2aTexture one = t; one.offset += uint32_t(stride * face); one.cube = 0;
                if (!nv2a_backend_decode_texture(&one, decoded.data() + size_t(face) * t.width * t.height)) stop("unsupported texture decode", t.color);
            }
            if (!cached.texture) {
                glGenTextures(1, &cached.texture); glBindTexture(GL_TEXTURE_2D_ARRAY, cached.texture);
                glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGBA8, GLsizei(t.width), GLsizei(t.height), GLsizei(faces));
                cached.faces = faces;
            } else glBindTexture(GL_TEXTURE_2D_ARRAY, cached.texture);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, GLsizei(t.width), GLsizei(t.height), GLsizei(faces),
                            GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, decoded.data());
            gl_check("texture upload");
            cached.raw.assign(guest(t.offset), guest(t.offset) + size);
            if (palette) cached.palette.assign(guest(t.palette), guest(t.palette) + 1024);
        }
        return cached.texture;
    }
    void bind_states(const DrawState &p, Depth *z) {
        const auto &s = p.state;
        if (s.blend_enable) {
            glEnable(GL_BLEND);
            glBlendFunc(factor(s.blend_src), factor(s.blend_dst));
            glBlendEquation(equation(s.blend_eq ? s.blend_eq : 0x8006));
        } else {
            // D3D11 validates the factors even when blending is off.
            factor(s.blend_src); factor(s.blend_dst); equation(s.blend_eq ? s.blend_eq : 0x8006);
            glDisable(GL_BLEND);
        }
        float color[4]; unpack(s.blend_color, color);
        glBlendColor(color[0], color[1], color[2], color[3]);
        glColorMask((s.color_mask >> 16) & 1, (s.color_mask >> 8) & 1, s.color_mask & 1, (s.color_mask >> 24) & 1);
        bool depth_on = z && (s.depth_test_enable || s.depth_write);
        if (depth_on) {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(s.depth_test_enable ? compare(s.depth_func) : GL_ALWAYS);
            glDepthMask(s.depth_write ? GL_TRUE : GL_FALSE);
        } else glDisable(GL_DEPTH_TEST);
        GLenum func = compare(s.stencil_func ? s.stencil_func : 0x207);
        GLenum fail = stencil(s.stencil_enable ? s.stencil_fail : 0x1E00);
        GLenum zfail = stencil(s.stencil_enable ? s.stencil_zfail : 0x1E00);
        GLenum zpass = stencil(s.stencil_enable ? s.stencil_zpass : 0x1E00);
        if (z && s.stencil_enable) {
            glEnable(GL_STENCIL_TEST);
            glStencilFunc(func, GLint(s.stencil_ref & 255), s.stencil_func_mask & 255);
            glStencilMask(s.stencil_write_mask & 255);
            glStencilOp(fail, zfail, zpass);
        } else glDisable(GL_STENCIL_TEST);
        // D3D11 FrontCounterClockwise; glClipControl(GL_UPPER_LEFT) keeps
        // D3D's screen-space orientation.
        glFrontFace(s.front_face == 0x901 ? GL_CCW : GL_CW);
        if (!s.cull_enable) glDisable(GL_CULL_FACE);
        else { glEnable(GL_CULL_FACE); glCullFace(s.cull_face == 0x404 ? GL_FRONT : GL_BACK); }
    }
    void create() {
        if (epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_MESA_platform_surfaceless") && !std::getenv("PUNISHER_GL_DEFAULT_DISPLAY"))
            display = eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        if (display == EGL_NO_DISPLAY) display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        EGLint major = 0, minor = 0;
        if (display == EGL_NO_DISPLAY || !eglInitialize(display, &major, &minor)) stop("EGL initialisation", eglGetError());
        if (!eglBindAPI(EGL_OPENGL_API)) stop("EGL OpenGL API", eglGetError());
        const EGLint config_attributes[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE};
        EGLConfig config = nullptr; EGLint configs = 0;
        eglChooseConfig(display, config_attributes, &config, 1, &configs);
        const EGLint context_attributes[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
            EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
        egl = eglCreateContext(display, configs ? config : EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, context_attributes);
        if (egl == EGL_NO_CONTEXT) stop("EGL OpenGL 3.3 core context", eglGetError());
        EGLSurface surface = EGL_NO_SURFACE;
        if (!epoxy_has_egl_extension(display, "EGL_KHR_surfaceless_context")) {
            const EGLint pbuffer[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
            surface = eglCreatePbufferSurface(display, config, pbuffer);
        }
        if (!eglMakeCurrent(display, surface, surface, egl)) stop("EGL make current", eglGetError());
        std::fprintf(stderr, "[GL] %s | %s | EGL %d.%d\n", glGetString(GL_VERSION), glGetString(GL_RENDERER), major, minor);
        if (epoxy_gl_version() < 33) stop("OpenGL 3.3 required");
        if (epoxy_gl_version() < 45 && !epoxy_has_gl_extension("GL_ARB_clip_control")) stop("GL_ARB_clip_control required");
        if (epoxy_gl_version() < 42 && !epoxy_has_gl_extension("GL_ARB_texture_storage")) stop("GL_ARB_texture_storage required");
        glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
        glEnable(GL_DEPTH_CLAMP);       // D3D11 DepthClipEnable = FALSE
        glEnable(GL_SCISSOR_TEST);
        auto compile = [&](GLenum kind, const char *source) {
            GLuint shader = glCreateShader(kind);
            std::string text = source;
            if (std::getenv("PUNISHER_DISABLE_IDENTITY_TAIL")) text.insert(text.find('\n') + 1, "#define PUNISHER_DISABLE_IDENTITY_TAIL 1\n");
            const char *p = text.c_str(); glShaderSource(shader, 1, &p, nullptr); glCompileShader(shader);
            GLint ok = 0; glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
            if (!ok) { char log[4096]; glGetShaderInfoLog(shader, sizeof log, nullptr, log); std::fputs(log, stderr); stop("shader compile"); }
            return shader;
        };
        GLuint vs = compile(GL_VERTEX_SHADER, gl_vertex_shader), fs = compile(GL_FRAGMENT_SHADER, gl_fragment_shader);
        program = glCreateProgram(); glAttachShader(program, vs); glAttachShader(program, fs); glLinkProgram(program);
        GLint ok = 0; glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) { char log[4096]; glGetProgramInfoLog(program, sizeof log, nullptr, log); std::fputs(log, stderr); stop("shader link"); }
        glDeleteShader(vs); glDeleteShader(fs);
        glUseProgram(program);
        GLuint block = glGetUniformBlockIndex(program, "State");
        GLint block_size = 0; glGetActiveUniformBlockiv(program, block, GL_UNIFORM_BLOCK_DATA_SIZE, &block_size);
        if (block_size != GLint(sizeof(Constants))) stop("std140 block size", unsigned(block_size));
        glUniformBlockBinding(program, block, 0);
        const char *names[4] = {"tex0", "tex1", "tex2", "tex3"};
        for (int i = 0; i < 4; ++i) glUniform1i(glGetUniformLocation(program, names[i]), i);
        glGenBuffers(1, &ubo); glBindBuffer(GL_UNIFORM_BUFFER, ubo);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(Constants), nullptr, GL_STREAM_DRAW);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
        glGenVertexArrays(1, &vao); glBindVertexArray(vao);
        glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
        struct Attribute { GLuint location; GLint size; size_t offset; } attributes[] = {
            {0, 4, 0}, {1, 2, 20}, {2, 4, 28}, {3, 4, 44}, {4, 4, 60}, {5, 4, 76}, {6, 4, 92}, {7, 4, 108}, {8, 1, 124}};
        for (const auto &a : attributes) {
            glEnableVertexAttribArray(a.location);
            glVertexAttribPointer(a.location, a.size, GL_FLOAT, GL_FALSE, sizeof(Nv2aVertex), reinterpret_cast<const void *>(a.offset));
        }
        // Unbound D3D11 views sample zero; give unused units the same answer.
        const uint32_t zero = 0;
        glGenTextures(1, &dummy); glBindTexture(GL_TEXTURE_2D_ARRAY, dummy);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGBA8, 1, 1, 1);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, 1, 1, 1, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, &zero);
        gl_check("renderer creation");
    }
    void report() {
        if (!profile) return;
        auto now = std::chrono::steady_clock::now();
        if (now - report_time < std::chrono::seconds(5)) return;
        std::fprintf(stderr, "[GL PROFILE] draws %llu flushes %llu uploads %llu syncs %llu readbacks %llu readback %.1f MB texture-check %.1f MB\n",
            (unsigned long long)counts.draws, (unsigned long long)counts.flushes, (unsigned long long)counts.uploads,
            (unsigned long long)counts.syncs, (unsigned long long)counts.readbacks, counts.readback_bytes / 1048576.0, counts.texture_bytes / 1048576.0);
        std::fprintf(stderr, "[GL TIME] draw %.1f ms (flush %.1f, texture %.1f, target %.1f) sync %.1f ms (readback %.1f) per report; nested scopes\n",
            counts.draw_ms, counts.flush_ms, counts.texture_ms, counts.target_ms, counts.sync_ms, counts.readback_ms);
        counts = {}; report_time = now;
    }
public:
    Renderer() { create(); }
    void flush() {
        if (queued.empty()) return;
        counts.flushes++; Timer timing(counts.flush_ms, profile);
        const auto &p = pending; Target &t = *pending_target; Depth *z = depth(p.state, t.width, t.height);
        if (p.state.cull_enable && p.state.cull_face == 0x408) { queued.clear(); return; }
        bind_states(p, z);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo(t, p.state.zeta_va, z));
        glViewport(0, 0, GLsizei(t.width), GLsizei(t.height));
        // D3D11 clamps scissor rectangles to the target.
        GLint sl = GLint(std::min(p.surface.clip_x, t.width)), st = GLint(std::min(p.surface.clip_y, t.height));
        GLint sr = GLint(std::min(p.surface.clip_x + p.surface.width, t.width)), sb = GLint(std::min(p.surface.clip_y + p.surface.height, t.height));
        glScissor(sl, st, std::max(0, sr - sl), std::max(0, sb - st));
        Constants c{}; c.viewport[0] = float(t.width); c.viewport[1] = float(t.height);
        c.viewport[2] = ((p.surface.format >> 4) & 15) == 1 ? 1.0f / 65535.0f : 1.0f / 16777215.0f; c.viewport[3] = float(p.textured);
        if (p.use_rc) {
            const auto &rc = p.combiner; c.control[0] = rc.control; c.control[1] = rc.final0; c.control[2] = rc.final1; c.control[3] = rc.stage_program;
            for (GLuint i = 0; i < 8; ++i) {
                c.stages[i][0] = rc.color_icw[i]; c.stages[i][1] = rc.alpha_icw[i]; c.stages[i][2] = rc.color_ocw[i]; c.stages[i][3] = rc.alpha_ocw[i];
                unpack(rc.factor0[i], c.factor0[i]); unpack(rc.factor1[i], c.factor1[i]);
            }
            unpack(rc.final_c0, c.final0); unpack(rc.final_c1, c.final1); c.misc[0] = 1; c.misc[2] = rc.other_stage_input;
            std::memcpy(c.bump_matrix, rc.bump_matrix, sizeof c.bump_matrix);
        }
        for (GLuint s = 0; s < 4; ++s) {
            const auto &tex = p.textures[s];
            c.texture_scale[s][2] = tex.width ? 1.0f / tex.width : 1; c.texture_scale[s][3] = tex.height ? 1.0f / tex.height : 1;
            c.texture_scale[s][0] = normalized(tex.color) ? 1 : c.texture_scale[s][2]; c.texture_scale[s][1] = normalized(tex.color) ? 1 : c.texture_scale[s][3];
            c.texture_flags[s] = (tex.valid ? 1 : 0) | (tex.cube ? 2 : 0);
        }
        unpack(p.fog, c.fog_color); std::swap(c.fog_color[0], c.fog_color[2]);
        c.tests[0] = p.state.alpha_test_enable; c.tests[1] = p.state.alpha_func; c.tests[2] = p.state.alpha_ref; c.tests[3] = p.clip_plane;
        glBindBuffer(GL_UNIFORM_BUFFER, ubo);
        glBufferData(GL_UNIFORM_BUFFER, sizeof c, &c, GL_STREAM_DRAW);
        for (GLuint s = 0; s < 4; ++s) {
            glActiveTexture(GL_TEXTURE0 + s);
            glBindTexture(GL_TEXTURE_2D_ARRAY, pending_views[s] ? pending_views[s] : dummy);
            glBindSampler(s, pending_samplers[s]);
        }
        GLuint query = 0;
        if (p.state.zpass_enable) { glGenQueries(1, &query); glBeginQuery(GL_SAMPLES_PASSED, query); }
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(queued.size() * sizeof(Nv2aVertex)), queued.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(queued.size()));
        if (query) { glEndQuery(GL_SAMPLES_PASSED); occlusion.push_back(query); }
        gl_check("draw");
        // Positive homogeneous w makes the projected triangle convex. Bound
        // all possible color writes, with a pixel margin for raster rounding.
        // Unknown/nonpositive w conservatively retains the whole clip region.
        GLuint left = GLuint(sl), top = GLuint(st), right = GLuint(sr), bottom = GLuint(sb);
        float lo_x = float(right), lo_y = float(bottom), hi_x = float(left), hi_y = float(top); bool bounded = true;
        if (p.state.color_mask) for (const auto &v : queued) {
            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.rhw) || v.rhw <= 0) { bounded = false; break; }
            lo_x = std::min(lo_x, v.x); lo_y = std::min(lo_y, v.y); hi_x = std::max(hi_x, v.x); hi_y = std::max(hi_y, v.y);
        }
        if (!p.state.color_mask) { left = top = 0; right = bottom = 1; }
        else if (bounded) {
            left = GLuint(std::clamp(std::floor(lo_x) - 1, float(left), float(right)));
            top = GLuint(std::clamp(std::floor(lo_y) - 1, float(top), float(bottom)));
            right = GLuint(std::clamp(std::ceil(hi_x) + 1, float(left), float(right)));
            bottom = GLuint(std::clamp(std::ceil(hi_y) + 1, float(top), float(bottom)));
        }
        if (left >= right || top >= bottom) { left = top = 0; right = bottom = 1; }
        if (t.dirty) {
            t.dirty_left = std::min(t.dirty_left, left); t.dirty_top = std::min(t.dirty_top, top);
            t.dirty_right = std::max(t.dirty_right, right); t.dirty_bottom = std::max(t.dirty_bottom, bottom);
        } else { t.dirty_left = left; t.dirty_top = top; t.dirty_right = right; t.dirty_bottom = bottom; }
        t.dirty = true; queued.clear();
    }
    void draw(const Nv2aSurface &s, const Nv2aBatch &b) {
        counts.draws++; Timer timing(counts.draw_ms, profile);
        DrawState state{}; state.surface = s; state.state = *b.state; state.use_rc = b.combiner != nullptr; state.textured = b.texture != nullptr;
        if (b.combiner) state.combiner = *b.combiner;
        if (b.textures) std::memcpy(state.textures, b.textures, sizeof state.textures);
        else if (b.texture) state.textures[0] = *b.texture;
        state.clip_plane = b.clip_plane_mode; state.fog = b.fog_color;
        if (!queued.empty() && std::memcmp(&state, &pending, sizeof state)) flush();
        Target &rt = target(s);
        GLuint views[4]{}, sampler_states[4]{};
        for (GLuint st = 0; st < 4; ++st) {
            GLuint mode = state.use_rc ? (state.combiner.stage_program >> (st * 5)) & 31 : (st == 0 && state.textured ? 1 : 0);
            const bool dependent = mode == 6 || mode == 15 || mode == 16;
            if (dependent) {
                GLuint input = st < 2 ? 0 : (state.combiner.other_stage_input >> (16 + 4 * (st - 2))) & 15;
                if (st == 0 || input >= st) stop("invalid dependent texture input");
                if (mode == 6 && state.textures[st].cube) stop("unsupported bump cubemap");
            }
            if (mode > 5 && !dependent) {
                std::fprintf(stderr, "[GL STAGE] stage=%u mode=%u program=%08X color=%X\n", st, mode, state.combiner.stage_program, state.textures[st].color);
                stop("unsupported texture stage operation");
            }
            if ((mode >= 1 && mode <= 3) || dependent) {
                views[st] = sample(state.textures[st], rt);
                sampler_states[st] = sampler(state.textures[st]);
            }
        }
        pending = state; pending_target = &rt;
        std::memcpy(pending_views, views, sizeof views); std::memcpy(pending_samplers, sampler_states, sizeof sampler_states);
        queued.insert(queued.end(), b.vertices, b.vertices + b.count);
        if (queued.size() >= 65532) flush();
    }
    void clear(const Nv2aSurface &s, const Nv2aRenderState &original, uint32_t flags, uint32_t argb, uint32_t zstencil) {
        flush(); Nv2aSurface area = s; area.clip_x = s.clear_x; area.clip_y = s.clear_y; area.width = s.clear_width; area.height = s.clear_height;
        Nv2aRenderState state = original; state.blend_enable = 0; state.blend_src = 1; state.blend_dst = 0; state.blend_eq = 0x8006;
        state.alpha_test_enable = 0; state.cull_enable = 0; state.zpass_enable = 0;
        state.color_mask = ((flags & 0x10) ? 0x10000 : 0) | ((flags & 0x20) ? 0x100 : 0) | ((flags & 0x40) ? 1 : 0) | ((flags & 0x80) ? 0x1000000 : 0);
        state.depth_test_enable = (flags & 1) != 0; state.depth_write = (flags & 1) != 0; state.depth_func = 0x207;
        state.stencil_enable = (flags & 2) != 0; state.stencil_func = 0x207; state.stencil_func_mask = state.stencil_write_mask = 255;
        state.stencil_ref = zstencil & 255; state.stencil_fail = state.stencil_zfail = state.stencil_zpass = 0x1E01;
        float color[4]; unpack(argb, color); float zv = ((s.format >> 4) & 15) == 1 ? float(zstencil & 65535) : float(zstencil >> 8);
        Nv2aVertex v[6]{}; const GLuint ix[6] = {0, 1, 2, 0, 2, 3};
        float x[4] = {float(area.clip_x), float(area.clip_x + area.width), float(area.clip_x + area.width), float(area.clip_x)};
        float y[4] = {float(area.clip_y), float(area.clip_y), float(area.clip_y + area.height), float(area.clip_y + area.height)};
        for (GLuint i = 0; i < 6; ++i) { v[i].x = x[ix[i]]; v[i].y = y[ix[i]]; v[i].z = zv; v[i].rhw = 1; std::memcpy(v[i].color0, color, sizeof color); }
        Nv2aBatch batch{}; batch.vertices = v; batch.count = 6; batch.state = &state; draw(area, batch); flush();
    }
    uint32_t zpass(int reset) {
        flush();
        for (GLuint q : occlusion) {
            GLuint64 count = 0; glGetQueryObjectui64v(q, GL_QUERY_RESULT, &count);
            zpass_total += count; glDeleteQueries(1, &q);
        }
        occlusion.clear(); uint32_t result = uint32_t(zpass_total); if (reset) zpass_total = 0; return result;
    }
    void sync() {
        counts.syncs++;
        { Timer timing(counts.sync_ms, profile);
        flush();
        // glReadPixels into client memory completes all prior GPU work.
        for (auto &entry : targets) { readback(entry.second); entry.second.host_validated = false; } }
        report();
    }
    void shutdown() {
        flush(); for (auto &entry : targets) readback(entry.second);
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(display, egl); egl = EGL_NO_CONTEXT;
    }
};

std::unique_ptr<Renderer> renderer;
Renderer &get() { if (!renderer) renderer = std::make_unique<Renderer>(); return *renderer; }
void draw_callback(const Nv2aSurface *s, const Nv2aBatch *b) { get().draw(*s, *b); }
void clear_callback(const Nv2aSurface *s, const Nv2aRenderState *r, uint32_t f, uint32_t c, uint32_t z) { get().clear(*s, *r, f, c, z); }
void flip_callback() {}
void sync_callback() { if (renderer) renderer->sync(); }
void submit_callback() { if (renderer) renderer->flush(); }
uint32_t zpass_callback(int reset) { return renderer ? renderer->zpass(reset) : 0; }
const Nv2aBackend backend{clear_callback, draw_callback, flip_callback};
} // namespace

extern "C" int backend_recorder_install(const Nv2aBackend *, void (*)(void), void (*)(void), void (*)(void),
                                        uint32_t (*)(int)) __attribute__((weak));

extern "C" int punisher_gl_renderer_init(void) {
    const char *mode = std::getenv("PUNISHER_RENDERER");
    if (!mode || std::strcmp(mode, "gl")) return 0;
    if (!std::getenv("RECOMP_PB_EXEC")) { std::fputs("[GL] PUNISHER_RENDERER=gl needs RECOMP_PB_EXEC=1; software path kept\n", stderr); return 0; }
    // Same strip convention as the D3D11 renderer registration.
    setenv("RECOMP_STRIP_ALT_WINDING", "1", 0);
    // Optional stream recorder (backend_recorder.cpp, Linux game build only).
    if (!backend_recorder_install || !backend_recorder_install(&backend, sync_callback, submit_callback, sync_callback, zpass_callback)) {
        nv2a_backend_register_with_present_sync(&backend, sync_callback);
        nv2a_backend_register_execution_callbacks(submit_callback, sync_callback, zpass_callback);
    }
    std::fputs("[GL] experimental OpenGL renderer registered\n", stderr);
    return 1;
}

extern "C" void punisher_gl_renderer_shutdown(void) {
    if (renderer) { renderer->shutdown(); renderer.reset(); }
}
