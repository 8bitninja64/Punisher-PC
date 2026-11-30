#include <array>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cstdlib>
extern "C" {
#include "nv2a_backend.h"
}
using Callback=int (*)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*);
namespace {
struct Key {Nv2aSurface surface;Nv2aRenderState state;uint32_t clip,fog;float constants[NV2A_FIXED_CONSTANTS][4],scale[4],legacy[4];};
Key key{};Callback submit=nullptr;bool enabled=false;
using Input=std::array<float,36>;
std::vector<Input> inputs;std::vector<uint32_t> indices;
unsigned long long copied=0,groups=0,strips=0;
[[noreturn]] void fail(const char*why){std::fprintf(stderr,"owned grouping failure: %s\n",why);std::exit(91);}
}
extern "C" void owned_group_flush(){
 if(indices.empty())return;
 Nv2aBatch batch{};batch.state=&key.state;batch.clip_plane_mode=key.clip;batch.fog_color=key.fog;
 Nv2aFixedBatch raw{};raw.constants=key.constants;raw.inputs=reinterpret_cast<const float (*)[9][4]>(inputs.data());
 raw.indices=indices.data();raw.count=unsigned(indices.size());raw.vertex_count=unsigned(inputs.size());
 std::memcpy(raw.scale,key.scale,16);std::memcpy(raw.legacy,key.legacy,16);
 if(!submit(&key.surface,&batch,&raw))fail("renderer rejected owned batch");
 ++groups;inputs.clear();indices.clear();
}
extern "C" void owned_group_enable(int value){owned_group_flush();enabled=value!=0;copied=groups=strips=0;}
extern "C" int owned_group_draw(Callback callback,const Nv2aSurface*s,const Nv2aBatch*b,const Nv2aFixedBatch*r){
 if(submit&&submit!=callback)owned_group_flush();
 submit=callback;
 if(!enabled)return callback(s,b,r);
 bool eligible=b->state&&!b->state->zpass_enable&&!b->combiner&&!b->texture&&!b->vertices&&!b->count;
 if(b->textures)for(unsigned i=0;i<4;++i)eligible=eligible&&!b->textures[i].valid;
 if(!eligible){owned_group_flush();return callback(s,b,r);}
 if(!r->inputs||!r->constants||!r->indices||!r->count||r->count>65532||!r->vertex_count||r->vertex_count>65536)fail("invalid input range");
 for(unsigned i=0;i<r->count;++i)if(r->indices[i]>=r->vertex_count)fail("invalid index");
 Key next{};next.surface=*s;next.state=*b->state;next.clip=b->clip_plane_mode;next.fog=b->fog_color;
 std::memcpy(next.constants,r->constants,sizeof next.constants);std::memcpy(next.scale,r->scale,16);std::memcpy(next.legacy,r->legacy,16);
 if(!indices.empty()&&(std::memcmp(&key,&next,sizeof key)||inputs.size()+r->vertex_count>65536||indices.size()+r->count>65532))owned_group_flush();
 key=next;unsigned base=unsigned(inputs.size());
 inputs.resize(base+r->vertex_count);std::memcpy(inputs.data()+base,r->inputs,size_t(r->vertex_count)*sizeof(Input));
 for(unsigned i=0;i<r->count;++i)indices.push_back(base+r->indices[i]);
 copied+=sizeof(Key)+uint64_t(r->vertex_count)*sizeof(Input)+uint64_t(r->count)*4;++strips;
 return 1;
}
extern "C" void owned_group_report(){std::printf("owned strips=%llu renderer_groups=%llu copied_bytes=%llu\n",strips,groups,copied);}

extern "C" int owned_group_check(unsigned expected_strips,unsigned expected_groups){return strips==expected_strips&&groups==expected_groups;}
