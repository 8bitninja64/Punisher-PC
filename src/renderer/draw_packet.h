#pragma once
// API-neutral prepared draw for the two-stage graphics pipeline
// (docs/FRAME_RATE_ARCHITECTURE.md). The decode/prepare stage fills one of
// these from the backend callbacks and hands it to the submit stage. Every
// field is owned: no guest pointer, and no pointer into a callback argument,
// survives the prepare stage. A submit stage for another API (D3D11 today, a
// GL/Vulkan stage on Linux later) supplies its own resource bindings next to
// this record; nothing here names a graphics-API type.
//
// The caller includes nv2a_backend.h (and nv2a_combiner.h) before this file.
#include <cstdint>
#include <type_traits>
#include <vector>

// Not "DrawState": <windows.h> defines that name as a user32 macro.
struct Nv2aDrawState {
    Nv2aSurface surface{};Nv2aRenderState state{};Nv2aCombiner combiner{};
    Nv2aTexture textures[4]{};uint32_t use_rc=0,textured=0,clip_plane=0,fog=0;
};

namespace draw_packet {

// Vertex-program constants for a resident (GPU-transformed) draw.
enum class ConstantSource : uint8_t {
    Single,        // one 192-register program constant block (constants)
    ProgramTable,  // up to four 192-register blocks indexed per vertex (table)
    FixedTable,    // up to sixty 68-register fixed-function blocks (table)
};

struct PreparedDraw {
    Nv2aDrawState state{};                 // decoded NV2A pixel/raster state
    uint32_t target_width=0,target_height=0;
    int32_t scissor[4]{};              // left, top, right, bottom in target pixels
    alignas(16) uint8_t shader_constants[656]{}; // nv2a.hlsl cbuffer layout
    // Screen-space path: pre-transformed triangle list.
    std::vector<Nv2aVertex> vertices;
    // Resident path: packed per-vertex inputs, indices and program constants.
    bool resident=false,indexed=false;
    uint32_t input_stride=0,input_vertices=0,index_count=0;
    ConstantSource constant_source=ConstantSource::Single;
    std::vector<float> inputs;
    std::vector<uint32_t> indices;
    std::vector<float> table;
    float constants[192][4]{};
    float geometry_state[8]{};         // AA scale/near plane, legacy UV scale
    bool occlusion=false;              // accumulate passed samples (zpass)

    void recycle(size_t keep_bytes) {
        // Keep reasonable capacity so steady-state packets do not reallocate.
        auto trim=[keep_bytes](auto &v){v.clear();if(v.capacity()*sizeof(v[0])>keep_bytes)std::vector<std::decay_t<decltype(v[0])>>().swap(v);};
        trim(vertices);trim(inputs);trim(indices);trim(table);
        resident=indexed=occlusion=false;input_stride=input_vertices=index_count=0;
        constant_source=ConstantSource::Single;
    }
};

}  // namespace draw_packet
