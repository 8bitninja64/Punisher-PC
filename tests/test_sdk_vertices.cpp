// Actual SDK assembler and project ownership boundary, with synthetic memory.
// The memory/log shims are transport fixtures, not a full SDK kernel execution.
#include "gpu/vertex.h"
#include "kernel/kernel.h"
#include "sdk_owned_geometry.h"
#include "recorded_commands.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>
namespace kernel {uint8_t* g_base;}
namespace mem {uint32_t VirtualFromPhysical(uint32_t pa){return pa<kPhysicalSize?kContiguousBase|pa:pa;}}
namespace logx {void Write(Level,const char*,...) {}}
static void check(bool ok){if(!ok)throw std::runtime_error("SDK geometry mismatch");}
static uint32_t index(const gpu::Assembled& a,uint32_t i) {
    uint32_t result=0;std::memcpy(&result,static_cast<const uint8_t*>(a.index_src)+i*(a.index16?2:4),a.index16?2:4);return result;
}
static float value(const gpu::Assembled& a,unsigned vertex,unsigned component=0) {
    float result;std::memcpy(&result,a.buffers[0].src+size_t(vertex)*a.buffers[0].stride+component*4,4);return result;
}
int main() {
    try {
        std::vector<uint8_t> memory(4*1024*1024);
        kernel::g_base=reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(memory.data())-0x80000000ull);
        gpu::State state;state.vs_handle=2;state.streams[0]={0x80001000,12};
        kernel::W32(0x80001004,0x2000);
        auto seed=[&](unsigned stride){
            state.streams[0].stride=stride;
            for(uint32_t i=0;i<100005;++i){float xyz[3]={float(i)+.25f,float(i)+.5f,float(i)+.75f};std::memcpy(memory.data()+0x2000+size_t(i)*stride,xyz,12);}
        };
        seed(12);gpu::Assembled result;
        uint32_t wide[]={70000,70001,70002};
        check(gpu::Assemble32(state,5,3,wide,result));
        check(!result.index16 && result.index_count==3 && result.base_vertex==-70000);
        check(index(result,0)==70000 && value(result,0)==70000.25f);
        SdkOwnedGeometry owned(result);wide[0]=1;
        std::memset(memory.data()+0x2000+70000*12,0,36);
        result={};auto frozen=owned.view();
        check(index(frozen,0)==70000 && value(frozen,0)==70000.25f);
        auto copied=owned;auto moved=std::move(copied);
        check(index(moved.view(),0)==70000 && value(moved.view(),0)==70000.25f);
        seed(12);uint32_t sparse[]={1,70000,2};
        check(gpu::Assemble32(state,6,3,sparse,result));
        check(result.strip && !result.index_count && result.draw_count==3);
        check(value(result,0)==1.25f && value(result,1)==70000.25f && value(result,2)==2.25f);
        SdkOwnedGeometry gathered(result);result={};check(value(gathered.view(),1)==70000.25f);
        // Converted input path and topology rebuilding retain wide vertex IDs.
        seed(13);uint32_t fan[]={70000,70001,70002,70003};
        check(gpu::Assemble32(state,7,4,fan,result));
        check(result.index_count==6 && result.base_vertex==0 && result.buffers[0].stride==16);
        check(value(result,0)==70000.25f && value(result,3)==70003.25f && value(result,0,3)==1);
        const uint32_t expected[]={0,1,2,0,2,3};
        for(unsigned i=0;i<6;++i)check(index(result,i)==expected[i]);
        SdkOwnedGeometry converted(result);result={};check(value(converted.view(),3)==70003.25f);
        // Preserve the old 16-bit API in every topology on raw/converted paths.
        uint16_t small[]={2,4,7,9,11,12};uint32_t extended[]={2,4,7,9,11,12};
        for(auto stride:{12u,13u}){seed(stride);
            for(uint32_t prim=1;prim<=10;++prim){
                gpu::Assembled a,b;
                check(gpu::Assemble(state,prim,0,6,reinterpret_cast<const uint8_t*>(small),a));
                check(gpu::Assemble32(state,prim,6,extended,b));
                check(a.topology==b.topology && a.strip==b.strip && a.base_vertex==b.base_vertex && a.decode==b.decode);
                check(a.draw_count==b.draw_count && a.index_count==b.index_count && a.buffer_count==b.buffer_count);
                for(unsigned j=0;j<a.index_count;++j)check(index(a,j)==index(b,j));
                for(unsigned j=0;j<a.buffer_count;++j)check(a.buffers[j].bytes==b.buffers[j].bytes && !std::memcmp(a.buffers[j].src,b.buffers[j].src,a.buffers[j].bytes));
            }
        }
        uint32_t bad[]={0,UINT32_MAX,1};check(!gpu::Assemble32(state,5,3,bad,result));
        state.base_vertex=uint32_t(-1);check(gpu::Assemble32(state,5,6,extended,result));check(value(result,0)==1.25f);
        state.base_vertex=uint32_t(-10);check(!gpu::Assemble32(state,5,6,extended,result));state.base_vertex=0;
        check(!gpu::Assemble32(state,5,3,nullptr,result));
        // The recorded collector's 32-bit indices reach the actual SDK intact.
        recorded::Collector commands;
        check(commands.emit(0,0x17fc,6,0));
        check(commands.emit(0,0x1810,0x03011170,4)); // four vertices starting at 70000
        check(commands.emit(0,0x17fc,0,8));
        auto& draw=commands.draws[0];
        check(gpu::Assemble32(state,draw.primitive,uint32_t(draw.indices.size()),draw.indices.data(),result));
        check(value(result,0)==70000.25f && value(result,3)==70003.25f);
        gpu::Assembled invalid;invalid.buffer_count=17;bool rejected=false;
        try{SdkOwnedGeometry x(invalid);}catch(const std::runtime_error&){rejected=true;}check(rejected);
        std::puts("SDK wide geometry: dense/sparse/converted/topology, 16-bit equivalence and owned queued bytes PASS");
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
