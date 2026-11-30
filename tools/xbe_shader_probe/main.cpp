#include "gpu/shaders.h"
#include <d3dcompiler.h>
#include <cstdio>
#include <fstream>

static bool compile(const char* name, const std::string& source) {
    std::ofstream(std::string(name)+".hlsl") << source;
    ID3DBlob *code=nullptr,*errors=nullptr;
    HRESULT hr=D3DCompile(source.data(),source.size(),name,nullptr,nullptr,"main","vs_5_0",
                         D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&errors);
    if(errors){std::fwrite(errors->GetBufferPointer(),1,errors->GetBufferSize(),stderr);errors->Release();}
    std::printf("%s: HRESULT=%08lx bytes=%zu\n",name,static_cast<unsigned long>(hr),code?code->GetBufferSize():0);
    if(code)code->Release();
    return SUCCEEDED(hr);
}

int main() {
    // Project-authored synthetic NV2A instruction: MOV oPos.xyzw, v0; END.
    // No title shader or other commercial data is embedded in this tool.
    std::vector<uint32_t> mov={0,(1u<<21)|0x1b,2u<<26,(15u<<12)|(1u<<11)|1};
    bool ok=compile("synthetic_mov",gpu::VertexProgramHlsl(mov,1));
    ok=compile("synthetic_fixed",gpu::FixedVertexHlsl(1,false))&&ok;
    ok=compile("synthetic_pretransformed",gpu::FixedVertexHlsl(1,true))&&ok;
    std::puts("Compile feasibility only: no GPU/CPU equivalence or game rendering asserted.");
    return ok?0:1;
}
