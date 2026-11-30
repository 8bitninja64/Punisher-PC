#include "resident_program.h"
#include "gpu/shaders.h"
#include <stdexcept>

std::string resident_vertex_source(const uint32_t* program,unsigned instructions,uint16_t inputs) {
    if(!instructions||instructions>136)throw std::runtime_error("invalid resident program length");
    std::vector<uint32_t> words(program,program+instructions*4);
    auto source=gpu::VertexProgramHlsl(words,inputs);
    auto tail=source.rfind("    VOut o;");
    if(tail==std::string::npos)throw std::runtime_error("shader epilogue changed");
    source.erase(tail);
    auto replace=[&](const std::string& from,const std::string& to){auto at=source.find(from);
        if(at==std::string::npos)throw std::runtime_error("shader wrapper changed");source.replace(at,from.size(),to);};
    replace("register(b0)","register(b1)");
    replace("register(b1) {\n    float4 surf;","register(b3) {\n    float4 surf;");
    replace("VOut main(VIn i) {",R"(
struct ResidentVertex {
 float4 pos:POSITION; float4 d0:COLOR0; float4 d1:COLOR1;
 float4 t0:TEXCOORD0; float4 t1:TEXCOORD1; float4 t2:TEXCOORD2; float4 t3:TEXCOORD3;
 float fogc:FOG;
};
ResidentVertex main(VIn i) {
)");
    replace("oD1 = 0,","oD1 = float4(0,0,0,1),");
    source+=R"(
 ResidentVertex o; o.pos=oPos; o.d0=saturate(oD0); o.d1=saturate(oD1);
 o.t0=oT0; o.t1=oT1; o.t2=oT2; o.t3=oT3; o.fogc=oFog.x; return o; }
)";
    return source;
}
