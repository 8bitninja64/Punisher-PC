#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <chrono>
#include <cmath>
#include <array>
#include <limits>
#include "submission_workload.h"
#include "resident_program.h"
extern "C" {
#include "nv2a_backend.h"
#include "d3d11_renderer.h"
}
extern "C" void *xbox_QueryContiguousAliases(void **,void **,size_t*){return nullptr;}
static std::vector<uint8_t> memory(4*1024*1024);
static const Nv2aBackend *backend;
static void (*synchronize)();
static uint32_t (*query_samples)(int);
static int (*program_draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*);
extern "C" void nv2a_backend_register_program_callback(int (*draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*)){program_draw=draw;}
static int (*compact_program_draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*);
static int compact_handoff(const Nv2aSurface *s,const Nv2aBatch *b,const Nv2aProgramBatch *raw){
 // Supply the new ABI to all existing ownership, clipping, depth and mutation
 // tests. The temporary compact data dies immediately after callback return.
 if(raw->compact_inputs||!raw->inputs||!raw->instructions||raw->instructions>136)return compact_program_draw(s,b,raw);
 Nv2aProgramBatch compact=*raw;compact.input_mask=resident_input_mask(raw->program,raw->instructions);
 if(!compact.input_mask)compact.input_mask=1;
 std::vector<float> inputs;unsigned count=raw->indices?raw->vertex_count:raw->count;
 for(unsigned v=0;v<count;++v)for(unsigned a=0;a<16;++a)if(compact.input_mask&(1u<<a))
  inputs.insert(inputs.end(),raw->inputs[v][a],raw->inputs[v][a]+4);
 compact.inputs=nullptr;compact.compact_inputs=inputs.data();
 return compact_program_draw(s,b,&compact);
}
extern "C" void nv2a_backend_register_compact_program_callback(int (*draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*)){
 compact_program_draw=draw;program_draw=compact_handoff;
}
extern "C" void nv2a_backend_register_execution_callbacks(void (*)(),void (*)(),uint32_t (*q)(int)){query_samples=q;}
extern "C" ptrdiff_t xbox_GetMemoryOffset(){return reinterpret_cast<ptrdiff_t>(memory.data());}
extern "C" void xbox_FramebufferWindowStart(){}
extern "C" void nv2a_backend_register_with_present_sync(const Nv2aBackend *b,void (*s)()){backend=b;synchronize=s;}
// Deliberately simple test decoder: validates upload lifetime, not Xbox format decoding.
extern "C" int nv2a_backend_decode_texture(const Nv2aTexture *t,uint32_t *out){
 for(unsigned i=0;i<t->width*t->height;++i)out[i]=t->color==0xB?reinterpret_cast<uint32_t *>(memory.data()+t->palette)[memory[t->offset+i]]:reinterpret_cast<uint32_t *>(memory.data()+t->offset)[i];return 1;
}
static int (*fixed_draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*);
extern "C" void nv2a_backend_register_fixed_callback(int (*draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*),uint32_t){fixed_draw=draw;}
extern "C" void nv2a_backend_register_fixed_shared(int){}
extern "C" void nv2a_fixed_retain(void*){}
extern "C" void nv2a_fixed_release(void*){}
static int failures;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);++failures;}}while(0)
static uint32_t pixel(unsigned x,unsigned y){return reinterpret_cast<uint32_t *>(memory.data()+0x10000)[y*64+x];}
static void resident_tests(Nv2aSurface s,Nv2aRenderState r,bool clips_only=false) {
 struct ClipVertex {float p[4],color[4];};
 const uint32_t code[8]={0,(1u<<21)|0x1b,2u<<26,(15u<<12)|(1u<<11),
                       0,(1u<<21)|(3u<<9)|0x1b,2u<<26,(15u<<12)|(1u<<11)|(3u<<3)|1};
 float constants[192][4]{},inputs[3][16][4]{};
 const uint32_t identity_indices[3]={0,1,2};
 Nv2aBatch b{};b.state=&r;
 Nv2aProgramBatch raw{};raw.program=code;raw.instructions=2;raw.constants=constants;raw.inputs=inputs;raw.count=3;
 raw.scale[0]=raw.scale[1]=raw.scale[3]=1;raw.legacy[0]=raw.legacy[1]=1;
 if(compact_program_draw){
  auto invalid=raw;invalid.compact_inputs=&inputs[0][0][0];invalid.inputs=nullptr;
  for(unsigned mask:{0u,1u,8u,0xFFFFu,0x10009u}){invalid.input_mask=mask;CHECK(!compact_program_draw(&s,&b,&invalid));}
  invalid.input_mask=9;invalid.inputs=inputs;CHECK(!compact_program_draw(&s,&b,&invalid));
 }
 {
  uint32_t unsupported[8];std::memcpy(unsupported,code,sizeof code);unsupported[3]|=2;raw.program=unsupported;
  CHECK(!program_draw(&s,&b,&raw));
  std::memcpy(unsupported,code,sizeof code);unsupported[3]|=16u<<3;CHECK(!program_draw(&s,&b,&raw));
  // An inactive output field is not an unsupported instruction.
  std::memcpy(unsupported,code,sizeof code);unsupported[3]=(unsupported[3]&~(15u<<12))|(255u<<3);
  CHECK(program_draw(&s,&b,&raw));synchronize();
  raw.program=code;
 }
 auto reference=[&]() {
  std::vector<ClipVertex> polygon,originals;bool inside=true;
  for(auto &v:inputs){ClipVertex a{};std::memcpy(a.p,v[0],16);std::memcpy(a.color,v[3],16);
   if(a.p[3]==0&&!std::signbit(a.p[3]))a.p[3]=1;
   a.p[0]*=raw.scale[0];a.p[1]*=raw.scale[1];
   originals.push_back(a);
   for(int j=0;j<3;++j)a.p[j]*=a.p[3];
   for(auto value:a.p)if(!std::isfinite(value))return std::vector<Nv2aVertex>{};
   if(a.p[3]<.001f||(raw.scale[3]&&a.p[2]-raw.scale[2]*a.p[3]<0))inside=false;
   polygon.push_back(a);
  }
  for(unsigned plane=0;!inside&&plane<(raw.scale[3]?2u:1u);++plane){std::vector<ClipVertex> out;
   for(size_t i=0;i<polygon.size();++i){auto a=polygon[i],q=polygon[(i+1)%polygon.size()];
    float da=plane?a.p[2]-raw.scale[2]*a.p[3]:a.p[3]-.001f;
    float db=plane?q.p[2]-raw.scale[2]*q.p[3]:q.p[3]-.001f;
    if(da>=0)out.push_back(a);
    if((da>=0)!=(db>=0)){float t=da/(da-db);ClipVertex v;
     for(int j=0;j<4;++j){v.p[j]=a.p[j]+(q.p[j]-a.p[j])*t;v.color[j]=a.color[j]+(q.color[j]-a.color[j])*t;}
     if(plane)v.p[2]=raw.scale[2]*v.p[3];else v.p[3]=.001f;out.push_back(v);}
   }polygon=out;
  }
  if(inside)polygon=originals;
  std::vector<Nv2aVertex> vertices;
  for(size_t i=1;i+1<polygon.size();++i)for(size_t k:{size_t(0),i,i+1}){auto &a=polygon[k];Nv2aVertex v{};
   float divisor=inside?1:a.p[3];v.x=a.p[0]/divisor;v.y=a.p[1]/divisor;v.z=a.p[2]/divisor;v.rhw=1/a.p[3];v.fog=1;
   std::memcpy(v.color0,a.color,16);vertices.push_back(v);}
  return vertices;
 };
 for(unsigned scenario=0;scenario<16;++scenario) {
  raw.indices=scenario%2?nullptr:identity_indices;raw.vertex_count=3;
  float x[3]={8,56,8},y[3]={8,8,56};raw.scale[0]=raw.scale[1]=1;raw.scale[2]=0;raw.scale[3]=1;
  for(unsigned i=0;i<3;++i){inputs[i][0][0]=x[i];inputs[i][0][1]=y[i];inputs[i][0][2]=100;inputs[i][0][3]=1;
   inputs[i][3][0]=inputs[i][3][3]=1;inputs[i][3][1]=inputs[i][3][2]=0;}
  if(scenario==1)inputs[0][0][2]=-100; // crosses near plane
  if(scenario==2)for(auto &v:inputs)v[0][2]=-100;
  if(scenario==3)inputs[0][0][3]=-1; // crosses eye plane
  if(scenario==4)for(auto &v:inputs)v[0][3]=-1;
  if(scenario==5)for(auto &v:inputs)v[0][3]=0; // positive-zero convention
  if(scenario==6)for(auto &v:inputs)v[0][3]=-0.0f;
  if(scenario==7){raw.scale[2]=150;inputs[1][0][2]=300;}
  if(scenario==8){raw.scale[3]=0;inputs[0][0][2]=-100;}
  if(scenario==9){inputs[0][0][0]=-32;inputs[1][0][0]=96;inputs[2][0][1]=96;}
  if(scenario==10){inputs[0][0][2]=-100;inputs[1][3][1]=1;inputs[2][3][2]=1;}
  if(scenario==11){inputs[0][0][3]=.0005f;inputs[1][0][3]=2;}
  if(scenario==12){inputs[0][0][3]=1.7f;inputs[1][0][3]=2.3f;inputs[2][0][3]=4.1f;}
  if(scenario==13)for(auto &v:inputs)v[0][2]=20000000;
  if(scenario==14)inputs[0][0][0]=std::numeric_limits<float>::quiet_NaN();
  if(scenario==15)raw.scale[0]=raw.scale[1]=2;
  std::vector<uint8_t> images[2];
  for(unsigned mode=0;mode<2;++mode) {
   backend->clear(&s,&r,0xF3,0xFF000000,0xFFFFFF00);
   if(mode)CHECK(program_draw(&s,&b,&raw));
   else {auto v=reference();if(!v.empty()){b.vertices=v.data();b.count=unsigned(v.size());backend->draw(&s,&b);}}
   synchronize();images[mode].assign(memory.begin()+s.color_va,memory.begin()+s.color_va+64*256);
  }
  unsigned coverage=0,large=0;
  for(size_t i=0;i<images[0].size();i+=4){bool a=images[0][i]||images[0][i+1]||images[0][i+2],q=images[1][i]||images[1][i+1]||images[1][i+2];
   coverage+=a!=q;for(unsigned j=0;j<4;++j)large+=std::abs(int(images[0][i+j])-images[1][i+j])>1;}
  std::printf("resident clip case %u: coverage=%u channel_errors=%u\n",scenario,coverage,large);CHECK(!coverage&&!large);
  if(scenario==0||scenario==5)CHECK(pixel(12,12)==0xFFFF0000);
  if(scenario==2||scenario==4||scenario==6)CHECK(pixel(12,12)==0xFF000000);
 }
 if(clips_only)return; // Bounded timestamp fixture only; normal suites run all cases.
 // Depth written by a resident draw must be visible to ordinary draws, including EQUAL.
 raw.scale[0]=raw.scale[1]=1;raw.scale[2]=0;raw.scale[3]=1;
 raw.indices=identity_indices;
 for(auto &v:inputs){v[0][3]=1;v[0][2]=100;v[3][0]=v[3][3]=1;v[3][1]=v[3][2]=0;}
 // Borrowed inputs are owned before return; later caller edits must not leak.
 backend->clear(&s,&r,0xF3,0xFF000000,0xFFFFFF00);CHECK(program_draw(&s,&b,&raw));
 for(auto &v:inputs){v[3][0]=0;v[3][1]=1;}synchronize();CHECK(pixel(12,12)==0xFFFF0000);
 CHECK(program_draw(&s,&b,&raw));for(auto &v:inputs){v[3][1]=0;v[3][2]=1;}
 CHECK(program_draw(&s,&b,&raw));for(auto &v:inputs)v[3][2]=0;
 synchronize();CHECK(pixel(12,12)==0xFF0000FF);
 // A guest texture edit between resident draws must flush before upload.
 Nv2aTexture texture{};texture.offset=0x3F0000;texture.width=texture.height=1;texture.pitch=4;
 texture.color=0x12;texture.valid=1;texture.addr_u=texture.addr_v=3;texture.levels=1;b.texture=&texture;
 for(auto &v:inputs)for(unsigned j=0;j<4;++j)v[3][j]=1;
 backend->clear(&s,&r,0xF3,0xFF000000,0xFFFFFF00);
 *reinterpret_cast<uint32_t*>(memory.data()+texture.offset)=0xFFFF0000;CHECK(program_draw(&s,&b,&raw));
 *reinterpret_cast<uint32_t*>(memory.data()+texture.offset)=0xFF00FF00;
 for(auto &v:inputs)v[0][0]+=24;CHECK(program_draw(&s,&b,&raw));synchronize();
 CHECK(pixel(12,12)==0xFFFF0000);CHECK(pixel(44,12)==0xFF00FF00);
 b.texture=nullptr;for(auto &v:inputs){v[0][0]-=24;v[3][0]=v[3][3]=1;v[3][1]=v[3][2]=0;}
 r.depth_test_enable=r.depth_write=1;r.depth_func=0x201;
 for(unsigned func:{0x201u,0x202u,0x203u,0x204u,0x205u,0x206u,0x207u})for(float z:{99.0f,100.0f,101.0f}) {
  backend->clear(&s,&r,0xF3,0xFF000000,0xFFFFFF00);r.depth_func=0x201;CHECK(program_draw(&s,&b,&raw));
  auto v=reference();for(auto &a:v){a.z=z;a.color0[0]=0;a.color0[1]=1;}
  r.depth_func=func;b.vertices=v.data();b.count=unsigned(v.size());backend->draw(&s,&b);synchronize();
  bool pass=func==0x207||(func==0x201&&z<100)||(func==0x202&&z==100)||(func==0x203&&z<=100)||
            (func==0x204&&z>100)||(func==0x205&&z!=100)||(func==0x206&&z>=100);
  CHECK(pixel(12,12)==(pass?0xFF00FF00:0xFFFF0000));
 }
 // Constants at both ends of the file drive color. Changes after submission
 // must retain the old draw's color, including across ordinary/resident switches.
 r.depth_test_enable=r.depth_write=0;r.zeta_va=0;r.blend_enable=0;
 uint32_t constant_code[8];std::memcpy(constant_code,code,sizeof code);constant_code[6]=3u<<26;
 raw.program=constant_code;raw.indices=identity_indices;raw.vertex_count=3;raw.count=3;
 backend->clear(&s,&r,0xF0,0xFF000000,0);
 for(unsigned part=0;part<3;++part){
  unsigned slot=part==1?191:0;constant_code[5]=(1u<<21)|(slot<<13)|0x1b;
  for(unsigned j=0;j<4;++j)constants[slot][j]=(j==part||j==3)?1.0f:0.0f;
  for(unsigned i=0;i<3;++i){inputs[i][0][0]=(part==1?36.0f:8.0f)+(i==1?20:0);inputs[i][0][1]=(part==2?36.0f:8.0f)+(i==2?20:0);}
  CHECK(program_draw(&s,&b,&raw));
 }
 std::memset(constants,0,sizeof constants);synchronize();
 CHECK(pixel(12,12)==0xFFFF0000);CHECK(pixel(40,12)==0xFF00FF00);CHECK(pixel(12,40)==0xFF0000FF);
 raw.program=code;
 // Sparse attribute layouts, including the last slot, retain every live input.
 for(unsigned attr=1;attr<16;++attr){
  uint32_t sparse[8];std::memcpy(sparse,code,sizeof code);sparse[5]=(1u<<21)|(attr<<9)|0x1b;
  raw.program=sparse;
  for(unsigned i=0;i<3;++i){inputs[i][0][0]=i==1?56:8;inputs[i][0][1]=i==2?56:8;
   for(unsigned j=0;j<4;++j)inputs[i][attr][j]=(j==attr%3||j==3)?1.0f:0.0f;}
  backend->clear(&s,&r,0xF0,0xFF000000,0);CHECK(program_draw(&s,&b,&raw));synchronize();
  CHECK(pixel(12,12)==(0xFF000000u|(255u<<(16-8*(attr%3)))));
 }
 raw.program=code;
 // Queue across append/wrap boundaries before any CPU-visible completion.
 // Ordinary vertices, raw attributes and 32-bit indices have separate backings.
 r.depth_test_enable=r.depth_write=0;r.zeta_va=0;r.blend_src=1;r.blend_dst=0;r.blend_eq=0x8006;
 std::vector<Nv2aVertex> many(30000);
 std::vector<std::array<float,64>> attributes(30000);
 std::vector<uint32_t> indices(30000);for(unsigned i=0;i<indices.size();++i)indices[i]=i%3;
 for(unsigned phase=0;phase<3;++phase){
  backend->clear(&s,&r,0xF0,0xFF000000,0);
  for(unsigned part=0;part<3;++part){
   unsigned count=part==2?6000:30000;float x=part==1?36.0f:8.0f,y=part==2?36.0f:8.0f;
   for(unsigned i=0;i<3;++i){
    Nv2aVertex v{};v.x=x+(i==1?20:0);v.y=y+(i==2?20:0);v.z=100;v.rhw=1;v.color0[part]=v.color0[3]=1;
    for(unsigned j=i;j<count;j+=3)many[j]=v;
    attributes[i].fill(0);attributes[i][0]=v.x;attributes[i][1]=v.y;attributes[i][2]=100;attributes[i][3]=1;
    attributes[i][3*4+part]=attributes[i][3*4+3]=1;
   }
   r.blend_enable=part&1;constants[0][0]=float(part+phase*3);
   if(phase==0){b.vertices=many.data();b.count=count;backend->draw(&s,&b);}
   else {
    raw.inputs=reinterpret_cast<const float (*)[16][4]>(attributes.data());raw.indices=indices.data();
    raw.vertex_count=phase==1?count:3;raw.count=phase==1?3:count;
    CHECK(program_draw(&s,&b,&raw));
   }
  }
  std::fill(many.begin(),many.end(),Nv2aVertex{});for(auto& a:attributes)a.fill(0);
  synchronize();CHECK(pixel(12,12)==0xFFFF0000);CHECK(pixel(40,12)==0xFF00FF00);CHECK(pixel(12,40)==0xFF0000FF);
 }
 unsigned long long discards=0,appends=0,uploaded=0;probe_renderer_upload_stats(&discards,&appends,&uploaded);
 CHECK(discards>0&&uploaded>0);CHECK(std::getenv("PUNISHER_VERTEX_UPLOAD_RING")?appends>0:appends==0);
 std::printf("upload append/wrap and queued ownership: discards=%llu appends=%llu bytes=%llu\n",discards,appends,uploaded);
 unsigned long long uploads=0,reuses=0,bytes=0;probe_renderer_constant_stats(&uploads,&reuses,&bytes);
 CHECK(uploads>0&&bytes>0);CHECK(std::getenv("PUNISHER_CONSTANT_UPLOAD_CACHE")?reuses>0:reuses==0);
 std::printf("constant uploads=%llu reused=%llu bytes=%llu\n",uploads,reuses,bytes);
 // Repeated immutable inputs, then edits outside every sampled lookup window.
 // Reuse requires exact bytes, including indices and caller-owned input changes.
 raw.program=code;raw.instructions=2;r.blend_enable=0;
 std::vector<std::array<float,64>> cached_inputs(96);
 std::vector<uint32_t> cached_indices(96);
 for(unsigned i=0;i<96;++i){auto &v=cached_inputs[i];
  v[0]=8+(i%3==1?16.0f:0);v[1]=8+(i%3==2?16.0f:0);v[2]=100;v[3]=1;
  v[12]=v[15]=1;cached_indices[i]=i%3;}
 for(unsigned i=3;i<6;++i){cached_inputs[i][0]+=32;cached_inputs[i][12]=0;cached_inputs[i][13]=1;}
 raw.inputs=reinterpret_cast<const float (*)[16][4]>(cached_inputs.data());raw.indices=cached_indices.data();raw.vertex_count=96;raw.count=96;
 auto cached_draw=[&]{backend->clear(&s,&r,0xF0,0xFF000000,0);CHECK(program_draw(&s,&b,&raw));synchronize();};
 ProbeGeometryStats before{},after{};probe_renderer_geometry_stats(&before);
 for(unsigned repeat=0;repeat<3;++repeat){cached_draw();CHECK(pixel(12,12)==0xFFFF0000);CHECK(pixel(44,12)==0xFF000000);}
 for(unsigned i=6;i<9;++i)cached_indices[i]=i-3;
 cached_draw();CHECK(pixel(12,12)==0xFFFF0000);CHECK(pixel(44,12)==0xFF00FF00);
 cached_draw(); // Admit this new exact index snapshot.
 for(unsigned i=3;i<6;++i){cached_inputs[i][13]=0;cached_inputs[i][14]=1;}
 cached_draw();CHECK(pixel(44,12)==0xFF0000FF);
 cached_draw(); // Admit the new vertex snapshot, then queue and mutate caller memory.
 backend->clear(&s,&r,0xF0,0xFF000000,0);CHECK(program_draw(&s,&b,&raw));
 for(auto &v:cached_inputs)v.fill(0);std::fill(cached_indices.begin(),cached_indices.end(),0);
 synchronize();CHECK(pixel(44,12)==0xFF0000FF);
 // More distinct inputs than the cache entry limit; evicted buffers may still
 // be used by outstanding draws. Constants/scale never become part of buffers.
 for(unsigned i=0;i<96;++i){auto &v=cached_inputs[i];v[0]=8+(i%3==1?16.0f:0);v[1]=8+(i%3==2?16.0f:0);v[2]=100;v[3]=1;v[12]=v[15]=1;cached_indices[i]=i%3;}
 backend->clear(&s,&r,0xF0,0xFF000000,0);
 for(unsigned variant=0;variant<520;++variant){cached_inputs[0][2]=float(100+variant);
  for(unsigned repeat=0;repeat<2;++repeat){r.blend_enable=repeat;CHECK(program_draw(&s,&b,&raw));}}
 synchronize();CHECK(pixel(12,12)==0xFFFF0000);
 // Full-width layouts exceed the byte limit independently of the entry limit.
 // Completed immutable buffers must remain correct while older queued ones evict.
 for(auto &a:attributes)a.fill(0);
 for(unsigned i=0;i<3;++i){attributes[i][0]=8+(i==1?16.0f:0);attributes[i][1]=8+(i==2?16.0f:0);
  attributes[i][2]=100;attributes[i][3]=1;attributes[i][12]=attributes[i][15]=1;}
 raw.inputs=reinterpret_cast<const float (*)[16][4]>(attributes.data());raw.vertex_count=unsigned(attributes.size());
 raw.indices=identity_indices;raw.count=3;
 for(unsigned variant=0;variant<10;++variant){attributes[0][2]=float(100+variant);
  for(unsigned repeat=0;repeat<2;++repeat){r.blend_enable=repeat;CHECK(program_draw(&s,&b,&raw));}}
 synchronize();CHECK(pixel(12,12)==0xFFFF0000);
 probe_renderer_geometry_stats(&after);
 if(std::getenv("PUNISHER_GEOMETRY_CACHE")){
  CHECK(after.hits>before.hits&&after.creations>before.creations);
  CHECK(after.collisions>=before.collisions+2);CHECK(after.evictions>before.evictions);
  CHECK(after.resident_bytes<=64*1024*1024);
 }else CHECK(after.hits==0&&after.creations==0);
 std::printf("geometry exactness: hits=%llu collisions=%llu evictions=%llu resident_bytes=%llu\n",after.hits,after.collisions,after.evictions,after.resident_bytes);
}
// No game assets or boot: exercise real renderer mutation and completion paths.
static void mutation_tests(Nv2aSurface s,Nv2aRenderState r) {
 r.depth_test_enable=r.depth_write=0;r.zeta_va=0;
 Nv2aVertex vertices[3]{};
 vertices[0].x=8;vertices[0].y=8;vertices[1].x=32;vertices[1].y=8;vertices[2].x=8;vertices[2].y=32;
 for(auto &v:vertices){v.rhw=1;v.z=100;for(float &c:v.color0)c=1;v.u=25.5f;v.v=.5f;}
 Nv2aTexture t{};t.offset=0x100000;t.width=t.height=256;t.pitch=1024;t.color=0x12;
 t.valid=1;t.addr_u=t.addr_v=3;t.levels=1;
 Nv2aBatch b{};b.vertices=vertices;b.count=3;b.state=&r;b.texture=&t;
 auto words=reinterpret_cast<uint32_t*>(memory.data()+t.offset);
 for(unsigned i=0;i<256*256;++i)words[i]=0xFF000000;
 backend->clear(&s,&r,0xF0,0xFF000000,0);
 backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFF000000);
 // Offset 100 is missed by both researched large-texture sampling patterns.
 memory[t.offset+100]=255;
 backend->draw(&s,&b);
 // Two modifications without Present/synchronization; earlier queued pixels
 // must use the earlier version, not the final CPU bytes.
 words[25]=0xFF00FF00;for(auto &v:vertices)v.x+=32;
 backend->draw(&s,&b);synchronize();
 CHECK(pixel(12,12)==0xFF0000FF);CHECK(pixel(44,12)==0xFF00FF00);
 // Same allocation reused without a descriptor change.
 words[25]=0xFFFF0000;backend->draw(&s,&b);synchronize();CHECK(pixel(44,12)==0xFFFF0000);
 // Palettes change independently of large index buffers.
 t.color=0xB;t.width=t.height=512;t.pitch=512;t.palette=0x150000;
 std::memset(memory.data()+t.offset,7,512*512);
 auto palette=reinterpret_cast<uint32_t*>(memory.data()+t.palette);palette[7]=0xFFFFFF00;
 for(auto &v:vertices){v.u=100.5f/512;v.v=.5f/512;v.x-=32;}
 backend->draw(&s,&b);palette[7]=0xFF0000FF;
 for(auto &v:vertices)v.x+=32;
 backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFFFFFF00);CHECK(pixel(44,12)==0xFF0000FF);
 // Several dirty targets complete at one boundary, including overlapping
 // guest ranges: map/copyback order must remain the reference map order.
 Nv2aSurface a=s,c=s;a.color_va=0x180000;c.color_va=a.color_va+128;
 backend->clear(&a,&r,0xF0,0xFFFF0000,0);backend->clear(&c,&r,0xF0,0xFF00FF00,0);
 synchronize();
 CHECK(*reinterpret_cast<uint32_t*>(memory.data()+a.color_va)==0xFFFF0000);
 CHECK(*reinterpret_cast<uint32_t*>(memory.data()+c.color_va)==0xFF00FF00);
 synchronize(); // a clean synchronization must not overwrite a later CPU edit
 *reinterpret_cast<uint32_t*>(memory.data()+a.color_va)=0xFF123456;synchronize();
 CHECK(*reinterpret_cast<uint32_t*>(memory.data()+a.color_va)==0xFF123456);
 std::puts("offline texture mutation/completion fixtures completed");
}
static void submission_probe(const char* output,bool resident=false,bool streaming=false) {
 Nv2aSurface surface{};surface.color_va=0x100000;surface.width=surface.height=surface.clear_width=surface.clear_height=64;
 surface.pitch=256;surface.bytes_per_pixel=4;surface.aa_sx=surface.aa_sy=1;surface.format=0x28;
 Nv2aRenderState state{};state.color_mask=0x01010101;state.blend_src=1;state.blend_eq=0x8006;
 Nv2aTexture texture{};texture.offset=0x200000;texture.width=texture.height=128;texture.pitch=512;texture.color=0x12;
 texture.valid=1;texture.levels=1;texture.addr_u=texture.addr_v=3;
 for(unsigned i=0;i<128*128;++i)reinterpret_cast<uint32_t*>(memory.data()+texture.offset)[i]=0xFF40A0C0;
 Nv2aVertex vertices[3]{};vertices[0].x=8;vertices[0].y=8;vertices[1].x=56;vertices[1].y=8;vertices[2].x=8;vertices[2].y=56;
 for(auto& v:vertices){v.rhw=1;v.z=.5f;v.u=v.v=.5f;for(auto& c:v.color0)c=1;}
 Nv2aBatch batch{};batch.vertices=vertices;batch.count=3;batch.state=&state;batch.texture=&texture;
 if(streaming) {
  // Approximately 70 KiB per state-changing ordinary draw, matching the measured
  // upload-size class. Synthetic positions/colors; no captured game geometry.
  vertices[1].x=24;vertices[2].y=24;
  std::vector<Nv2aVertex> stream(552);for(unsigned i=0;i<stream.size();++i)stream[i]=vertices[i%3];
  batch.vertices=stream.data();batch.count=unsigned(stream.size());unsigned draw=0;
  submission_workload(std::getenv("PUNISHER_SIZED_UPLOADS")?"d3d11_sized_uploads":std::getenv("PUNISHER_UNBOUND_UPLOAD")?"d3d11_unbound_upload":"d3d11_ordinary_stream",output,
   [&]{backend->clear(&surface,&state,0xF0,0xFF102030,0);},
   [&](unsigned){state.blend_enable=(draw++)&1;backend->draw(&surface,&batch);},
   [&]{synchronize();},[&]{return memory.data()+surface.color_va;},128,4);
 } else if(resident) {
  const uint32_t code[12]={0,(1u<<21)|0x1b,2u<<26,(15u<<12)|(1u<<11),
   0,(1u<<21)|(3u<<9)|0x1b,2u<<26,(15u<<12)|(1u<<11)|(3u<<3),
   0,(1u<<21)|(9u<<9)|0x1b,2u<<26,(15u<<12)|(1u<<11)|(9u<<3)|1};
  float constants[192][4]{};std::vector<std::array<float,64>> input(384);
  std::vector<uint32_t> indices(768);
  for(unsigned i=0;i<input.size();++i){input[i][0]=i%3==1?24.0f:8.0f;input[i][1]=i%3==2?24.0f:8.0f;input[i][2]=100;input[i][3]=1;
   for(unsigned j=0;j<4;++j)input[i][12+j]=1;input[i][36]=input[i][37]=.5f;}
  for(unsigned i=0;i<indices.size();++i)indices[i]=i%unsigned(input.size());
  Nv2aProgramBatch raw{};raw.program=code;raw.instructions=3;raw.constants=constants;
  raw.inputs=reinterpret_cast<const float (*)[16][4]>(input.data());raw.indices=indices.data();raw.vertex_count=384;raw.count=768;
  raw.scale[0]=raw.scale[1]=raw.scale[3]=raw.legacy[0]=raw.legacy[1]=1;
  unsigned draw=0;
  submission_workload(std::getenv("PUNISHER_GEOMETRY_CACHE")?"d3d11_geometry_cache":std::getenv("PUNISHER_PACKED_INPUTS")?"d3d11_packed":std::getenv("PUNISHER_VERTEX_UPLOAD_RING")?"d3d11_resident_ring":"d3d11_resident",output,
   [&]{backend->clear(&surface,&state,0xF0,0xFF102030,0);},
   [&](unsigned){state.blend_enable=(draw++)&1;CHECK(program_draw(&surface,&batch,&raw));},
   [&]{synchronize();},[&]{return memory.data()+surface.color_va;},512,16);
 } else
 submission_workload(std::getenv("PUNISHER_CONSTANT_UPLOAD_CACHE")?"d3d11_constant_cache":std::getenv("PUNISHER_VERTEX_UPLOAD_RING")?"d3d11_upload_ring":"d3d11",output,[&]{backend->clear(&surface,&state,0xF0,0xFF102030,0);},
     [&](unsigned blend){state.blend_enable=blend;backend->draw(&surface,&batch);},
     [&]{synchronize();},[&]{return memory.data()+surface.color_va;});
 unsigned long long discards=0,appends=0,bytes=0;probe_renderer_upload_stats(&discards,&appends,&bytes);
 std::printf("[UPLOAD] {\"discards\":%llu,\"appends\":%llu,\"bytes\":%llu}\n",discards,appends,bytes);
 probe_renderer_constant_stats(&discards,&appends,&bytes);
 std::printf("[CONSTANT] {\"uploads\":%llu,\"reuses\":%llu,\"bytes\":%llu}\n",discards,appends,bytes);
 ProbeGeometryStats g{};probe_renderer_geometry_stats(&g);
 std::printf("[GEOMETRY] {\"hits\":%llu,\"misses\":%llu,\"collisions\":%llu,\"evictions\":%llu,\"creations\":%llu,\"compared_bytes\":%llu,\"created_bytes\":%llu,\"resident_bytes\":%llu}\n",
  g.hits,g.misses,g.collisions,g.evictions,g.creations,g.compared_bytes,g.created_bytes,g.resident_bytes);
}
#include "bump_mapping_cases.h"
#include "pixel_program_cases.h"
int main(int argc,char **argv){
 const bool bump_resident=argc==2&&!std::strcmp(argv[1],"--bump-resident");
 const bool resident_submission=argc==3&&!std::strcmp(argv[1],"--resident-submission");
 const bool streaming=argc==3&&!std::strcmp(argv[1],"--ordinary-streaming-submission");
 const bool submission=resident_submission||streaming||(argc==3&&!std::strcmp(argv[1],"--submission"));
 if(bump_resident||resident_submission||(argc>1&&std::strcmp(argv[1],"--resident")==0))_putenv_s("PUNISHER_RESIDENT_PROGRAMS","1");
 else if(argc>1&&!submission)_putenv_s("PUNISHER_READBACK_FULL","1");
 _putenv_s("PUNISHER_RENDERER","d3d11");probe_renderer_init();CHECK(backend&&synchronize);
 if(submission){submission_probe(argv[2],resident_submission,streaming);probe_renderer_shutdown();return failures?1:0;}
 Nv2aSurface s{};s.color_va=0x10000;s.width=s.height=s.clear_width=s.clear_height=64;s.pitch=256;s.bytes_per_pixel=4;s.aa_sx=s.aa_sy=1;s.format=0x28;
 Nv2aRenderState r{};r.color_mask=0x01010101;r.blend_src=1;r.blend_eq=0x8006;r.depth_func=0x201;r.zeta_va=0x20000;r.zeta_pitch=256;
 backend->clear(&s,&r,0xF3,0xFF000000,0xFFFFFF00);synchronize();CHECK(pixel(32,32)==0xFF000000);
 if(argc>=3&&!std::strcmp(argv[1],"--pixel-program")){
  for(int i=2;i<argc;++i)pixel_program_tests(argv[i],s,r);
  probe_renderer_shutdown();return failures?1:0;
 }
 if(argc==3&&!std::strcmp(argv[1],"--bump-guard")){
  bump_guard(s,r,unsigned(std::strtoul(argv[2],nullptr,10)));return 1;
 }
 if(bump_resident||(argc==2&&!std::strcmp(argv[1],"--bump"))){
  bump_tests(s,r,bump_resident);probe_renderer_shutdown();return failures?1:0;
 }
 if(argc==3&&(!std::strcmp(argv[1],"--renderdoc-capture")||!std::strcmp(argv[1],"--timestamp-capture"))) {
  const bool timestamps=!std::strcmp(argv[1],"--timestamp-capture");
  backend->flip(); // start a manual device capture at an ordinary guest boundary
  backend->clear(&s,&r,0xF3,0xFF102030,0xFFFFFF00);
  Nv2aVertex triangle[3]{};triangle[0].x=8;triangle[0].y=8;triangle[1].x=56;triangle[1].y=8;triangle[2].x=8;triangle[2].y=56;
  for(auto &v:triangle){v.rhw=1;v.z=100;v.color0[0]=v.color0[3]=1;}
  Nv2aBatch batch{};batch.vertices=triangle;batch.count=3;batch.state=&r;
  backend->draw(&s,&batch);synchronize();
  CHECK(pixel(12,12)==0xFFFF0000);CHECK(pixel(60,60)==0xFF102030);
  if(timestamps&&program_draw)resident_tests(s,r,true);
  backend->flip();
  if(timestamps){
   // Later real work submits the diagnostic End; collector never flushes.
   backend->clear(&s,&r,0xF0,0xFF102030,0);synchronize();
   for(unsigned i=0;i<64;++i){backend->clear(&s,&r,0xF0,0xFF102030,0);synchronize();backend->flip();}
  }
  FILE *output=std::fopen(argv[2],"wb");CHECK(output!=nullptr);
  if(output){CHECK(std::fwrite(memory.data()+s.color_va,1,16384,output)==16384);CHECK(std::fclose(output)==0);}
  probe_renderer_shutdown();return failures?1:0;
 }
 mutation_tests(s,r);
 if(program_draw){resident_tests(s,r);backend->clear(&s,&r,0xF3,0xFF000000,0xFFFFFF00);synchronize();}
 Nv2aVertex v[3]{};v[0].x=4;v[0].y=4;v[1].x=60;v[1].y=4;v[2].x=4;v[2].y=60;
 for(auto &p:v){p.rhw=1;p.z=100;p.color0[0]=p.color0[3]=1;}
 Nv2aBatch b{};b.vertices=v;b.count=3;b.state=&r;
 backend->draw(&s,&b);for(auto &p:v){p.color0[0]=0;p.color0[1]=1;}synchronize();
 CHECK(pixel(12,12)==0xFFFF0000);CHECK(pixel(60,60)==0xFF000000); // queued data must be owned
 r.depth_test_enable=r.depth_write=1;backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFF00FF00);
 for(auto &p:v){p.z=200;p.color0[1]=0;p.color0[2]=1;}backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFF00FF00);
 r.depth_test_enable=r.depth_write=0;r.blend_enable=1;r.blend_src=0x302;r.blend_dst=0x303;
 for(auto &p:v)p.color0[3]=0.5f;backend->draw(&s,&b);synchronize();
 CHECK(((pixel(12,12)>>8)&255)>=127 && ((pixel(12,12)>>8)&255)<=128);
 CHECK((pixel(12,12)&255)>=127 && (pixel(12,12)&255)<=128);
 r.blend_enable=0;Nv2aSurface partial=s;partial.clear_x=8;partial.clear_y=8;partial.clear_width=8;partial.clear_height=8;
 backend->clear(&partial,&r,0xF0,0xFFFFFFFF,0);synchronize();CHECK(pixel(12,12)==0xFFFFFFFF);CHECK(pixel(60,60)==0xFF000000);
 reinterpret_cast<uint32_t *>(memory.data()+s.color_va)[60*64+60]=0xFF123456;
 backend->draw(&s,&b);synchronize();CHECK(pixel(60,60)==0xFF123456);
 // Alternating CPU edits outside a small completed rectangle must remain
 // visible when that target is reused. Snapshot optimization must not hide them.
 for(unsigned i=0;i<8;++i) {
  uint32_t sentinel=0xFF102030+i;
  reinterpret_cast<uint32_t *>(memory.data()+s.color_va)[60*64+60]=sentinel;
  backend->clear(&partial,&r,0xF0,0xFF000000+i,0);synchronize();
  CHECK(pixel(60,60)==sentinel);CHECK(pixel(12,12)==0xFF000000+i);
 }
 Nv2aTexture t{};t.offset=0x30000;t.width=t.height=2;t.pitch=8;t.color=0x12;t.valid=1;t.addr_u=t.addr_v=3;t.levels=1;
 auto tex=reinterpret_cast<uint32_t *>(memory.data()+t.offset);for(int i=0;i<4;++i)tex[i]=0xFFFF00FF;
 for(auto &p:v){p.color0[0]=p.color0[1]=p.color0[2]=p.color0[3]=1;p.u=p.v=0.5f;}b.texture=&t;
 backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFFFF00FF);
 for(int i=0;i<4;++i)tex[i]=0xFF00FFFF;backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFF00FFFF);
 // Repeated descriptors must retain live texels, even with queued draws.
 for(int i=0;i<4;++i)tex[i]=0xFFFF0000;
 backend->draw(&s,&b);
 for(int i=0;i<4;++i)tex[i]=0xFF00FF00;
 backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFF00FF00);
 if(std::getenv("PUNISHER_TEXTURE_LOOKUP_BENCH")) {
  auto begin=std::chrono::steady_clock::now();
  for(unsigned i=0;i<100000;++i)backend->draw(&s,&b);
  synchronize();
  std::printf("texture lookup 100000 draws: %.3f ms\n",
   std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
 }
 t.color=0xB;t.palette=0x31000;std::memset(memory.data()+t.offset,3,4);reinterpret_cast<uint32_t *>(memory.data()+t.palette)[3]=0xFFFFFF00;
 backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFFFFFF00);
 reinterpret_cast<uint32_t *>(memory.data()+t.palette)[3]=0xFF0000FF;backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFF0000FF);

 // A completed render target can be rewritten by the guest CPU before it
 // is sampled. The direct SRV path must observe those writes too.
 Nv2aSurface source=s;source.color_va=0x60000;
 backend->clear(&source,&r,0xF0,0xFF0000FF,0);synchronize();
 t={};t.offset=source.color_va;t.width=t.height=64;t.pitch=256;
 t.color=0x12;t.valid=1;t.addr_u=t.addr_v=3;t.levels=1;
 backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFF0000FF);
 auto source_pixels=reinterpret_cast<uint32_t *>(memory.data()+source.color_va);
 for(unsigned i=0;i<64*64;++i)source_pixels[i]=0xFFFFFF00;
 backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFFFFFF00);

 b.texture=nullptr;r.blend_enable=0;r.alpha_test_enable=0;r.depth_test_enable=r.depth_write=0;
 Nv2aCombiner rc{};b.combiner=&rc;b.fog_color=0xFF995533;
 uint32_t seed=0x412AC;
 auto next=[&](){seed=seed*1664525u+1013904223u;return seed;};
 for(unsigned iteration=0;iteration<128;++iteration){
  rc={};rc.control=(1+iteration%8)|((iteration&1)?0x11100:0);rc.stage_program=0x21084;
  for(unsigned st=0;st<(rc.control&15);++st){
   rc.color_icw[st]=next();rc.alpha_icw[st]=next();
   const uint32_t mappings[]={0,8,16,24,32,48};
   rc.color_ocw[st]=0xCCD|((mappings[next()%6]|(next()&7))<<12);
   rc.alpha_ocw[st]=0xDCD|((mappings[next()%6]|(next()&4))<<12);
   rc.factor0[st]=next();rc.factor1[st]=next();
  }
  rc.final0=0x040C050D;rc.final1=0x01021C80;rc.final_c0=next();rc.final_c1=next();
  float fog[4]={0.2f,1.0f/3.0f,0.6f,0.6f},expected[4];
  for(auto &p:v){p.fog=0.6f;for(unsigned k=0;k<4;++k){p.color0[k]=0.15f+k*0.17f;p.color1[k]=0.75f-k*0.13f;
   for(unsigned st=0;st<4;++st)p.texcoord[st][k]=0.05f+0.05f*(st*4+k);}}
  nv2a_rc_eval(&rc,v[0].color0,v[0].color1,fog,v[0].texcoord,expected);
  backend->draw(&s,&b);synchronize();uint32_t result=pixel(12,12);const unsigned shifts[]={16,8,0,24};
  for(unsigned k=0;k<4;++k){int expected_byte=int(expected[k]*255+0.5f),actual=int((result>>shifts[k])&255);
   if(std::abs(expected_byte-actual)>1){std::fprintf(stderr,"combiner %u channel %u expected %d actual %d\n",iteration,k,expected_byte,actual);++failures;}}
 }
 // Compare common first-stage programs plus exact identity tails against the
 // independent scalar evaluator. Out-of-range inputs expose clamp ordering;
 // individual tail-bit mutations must fall back without losing their effect.
 unsigned identity_cases=0;
 auto check_identity=[&](){
  float fog[4]={0.2f,1.0f/3.0f,0.6f,0.6f},expected[4];
  nv2a_rc_eval(&rc,v[0].color0,v[0].color1,fog,v[0].texcoord,expected);
  backend->draw(&s,&b);synchronize();uint32_t result=pixel(12,12);const unsigned shifts[]={16,8,0,24};
  for(unsigned k=0;k<4;++k){int e=int(expected[k]*255+0.5f),a=int((result>>shifts[k])&255);
   if(std::abs(e-a)>1){std::fprintf(stderr,"identity case %u channel %u expected %d actual %d\n",identity_cases,k,e,a);++failures;}}
  ++identity_cases;
 };
 const uint32_t common_rgb[]={0x04200000,0x08040000,0x08010000,0x08040000,0x08010000};
 const uint32_t common_alpha[]={0x14200000,0x18140000,0x18110000,0x18140000,0x18110000};
 for(unsigned pattern=0;pattern<5;++pattern){
  for(auto &p:v){const float colors[]={-0.3f,0.4f,1.3f,0.7f},samples[]={1.0f,0.8f,0.2f,0.6f};
   for(unsigned k=0;k<4;++k){p.color0[k]=colors[k];p.texcoord[0][k]=samples[k];}}
  rc={};rc.stage_program=4;rc.final0=0xC;rc.final1=0x1C80;rc.factor0[0]=0xB13DA2E6;
  rc.color_icw[0]=common_rgb[pattern];rc.alpha_icw[0]=common_alpha[pattern];
  rc.color_ocw[0]=pattern<3?0xC00:0x10C00;rc.alpha_ocw[0]=0xC00;
  for(unsigned st=1;st<8;++st){rc.color_icw[st]=0x0C200000;rc.alpha_icw[st]=0x1C200000;
   rc.color_ocw[st]=rc.alpha_ocw[st]=0xC00;rc.factor0[st]=next();rc.factor1[st]=next();}
  for(unsigned n=1;n<=8;++n){rc.control=n|0x11100;check_identity();}
  rc.control=4;
  for(unsigned st=1;st<4;++st)for(uint32_t *word:{&rc.color_icw[st],&rc.alpha_icw[st],&rc.color_ocw[st],&rc.alpha_ocw[st]})
   for(unsigned bit=0;bit<32;++bit){*word^=1u<<bit;check_identity();*word^=1u<<bit;}
 }
 std::printf("combiner identity/mutation cases: %u\n",identity_cases);
 // Dependent reads use prior stage colors, not interpolated coordinates.
 // A four-color lookup makes channel order and input selection observable.
 Nv2aTexture lookup[4]{};
 for(auto &lt:lookup){lt.offset=0x70000;lt.width=lt.height=2;lt.pitch=8;lt.color=0x06;
  lt.valid=1;lt.addr_u=lt.addr_v=3;lt.levels=1;}
 auto lut=reinterpret_cast<uint32_t *>(memory.data()+0x70000);
 lut[0]=0xFFFF0000;lut[1]=0xFF00FF00;lut[2]=0xFF0000FF;lut[3]=0xFFFFFF00;
 b.textures=lookup;
 for(unsigned target_stage=1;target_stage<4;++target_stage)
 for(unsigned source_stage=0;source_stage<target_stage;++source_stage)
 for(unsigned mode=15;mode<=16;++mode){
  rc={};rc.stage_program=4|(4<<5)|(4<<10)|(4<<15);
  rc.stage_program=(rc.stage_program&~(31u<<(target_stage*5)))|(mode<<(target_stage*5));
  if(target_stage>=2)rc.other_stage_input=source_stage<<(16+4*(target_stage-2));
  // Final combiner D and G copy the selected texture's RGB and alpha.
  rc.final0=8+target_stage;rc.final1=(0x18+target_stage)<<8;
  for(auto &p:v){for(auto &tc:p.texcoord){tc[0]=tc[1]=tc[2]=tc[3]=0.25f;}
   p.texcoord[source_stage][0]=0.75f;p.texcoord[source_stage][1]=0.75f;
   p.texcoord[source_stage][2]=0.25f;p.texcoord[source_stage][3]=0.25f;}
  backend->draw(&s,&b);synchronize();
  CHECK(pixel(12,12)==(mode==15?0xFF0000FF:0xFF00FF00));
 }
 // Reuse is local to a draw, including identical descriptors on four stages.
 // A later draw must revalidate even without Present or a descriptor change.
 rc={};rc.stage_program=1|(1<<5)|(1<<10)|(1<<15);
 rc.final0=11;rc.final1=0x1B<<8;
 for(auto &p:v)for(auto &tc:p.texcoord){tc[0]=tc[1]=.75f;tc[2]=0;tc[3]=1;}
 for(uint32_t color:{0xFFFF00FFu,0xFF00FFFFu,0xFF123456u}) {
  lut[3]=color;backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==color);
 }
 b.textures=nullptr;
 b.combiner=nullptr;
 b.texture=nullptr;r.zpass_enable=1;query_samples(1);backend->draw(&s,&b);
 CHECK(query_samples(0)>1000);CHECK(query_samples(1)>1000);CHECK(query_samples(0)==0);

 r.zpass_enable=0;r.color_mask=0x01010101;r.stencil_enable=0;
 backend->clear(&s,&r,0xF3,0xFF000000,0xFFFFFF00);
 r.stencil_enable=1;r.stencil_func=0x207;r.stencil_func_mask=r.stencil_write_mask=255;
 r.stencil_ref=1;r.stencil_fail=r.stencil_zfail=0x1E00;r.stencil_zpass=0x1E01;r.color_mask=0;
 backend->draw(&s,&b);r.stencil_zpass=0;backend->draw(&s,&b);
 r.stencil_func=0x202;r.stencil_zpass=0x1E00;r.color_mask=0x01010101;
 backend->draw(&s,&b);synchronize();CHECK(pixel(12,12)==0xFF000000);

 Nv2aSurface sw=s;sw.color_va=0x40000;sw.width=sw.height=sw.clear_width=sw.clear_height=4;
 sw.pitch=16;sw.format=0x02020228;r.stencil_enable=0;r.zeta_va=0;
 backend->clear(&sw,&r,0xF0,0xFF0000FF,0);
 sw.clear_x=1;sw.clear_y=2;sw.clear_width=sw.clear_height=1;
 backend->clear(&sw,&r,0xF0,0xFFFFFF00,0);synchronize();
 auto morton=reinterpret_cast<uint32_t *>(memory.data()+sw.color_va);
 for(unsigned i=0;i<16;++i)CHECK(morton[i]==(i==9?0xFFFFFF00:0xFF0000FF));
 Nv2aSurface rgb=s;rgb.color_va=0x50000;rgb.bytes_per_pixel=2;rgb.pitch=128;rgb.format=0x15;
 backend->clear(&rgb,&r,0xF0,0xFFFF0000,0);synchronize();
 CHECK(reinterpret_cast<uint16_t *>(memory.data()+rgb.color_va)[12*64+12]==0xF800);
 // Differential stress: alternating clipped/scissored triangles, partial
 // clears and depth-only work. Full and bounded readback must leave identical
 // guest bytes after every synchronization, including untouched regions.
 uint64_t digest=1469598103934665603ull;
 auto hash_memory=[&](){for(uint8_t byte:memory){digest^=byte;digest*=1099511628211ull;}};
 for(unsigned iteration=0;iteration<96;++iteration) {
  Nv2aSurface area=(iteration%3==0)?sw:(iteration%3==1)?rgb:s;
  area.clip_x=area.clip_y=iteration%2;area.width-=area.clip_x;area.height-=area.clip_y;
  r.color_mask=iteration%7?0x01010101:0;r.zeta_va=0;r.stencil_enable=0;
  r.blend_enable=iteration%2;r.blend_src=0x302;r.blend_dst=0x303;
  for(auto &p:v) {
   p.x=float(int(next()%100)-20);p.y=float(int(next()%100)-20);
   p.rhw=0.2f+float(next()%100)/100;p.z=50;
   for(float &c:p.color0)c=float(next()%256)/255;
  }
  backend->draw(&area,&b);
  if(iteration%4==0){area.clear_x=1;area.clear_y=2;area.clear_width=area.clear_height=1;
   backend->clear(&area,&r,0xF0,next(),0);}
  synchronize();hash_memory();
 }
 if(std::getenv("PUNISHER_SNAPSHOT_BENCH")) {
  Nv2aSurface bench=s;bench.color_va=0x100000;bench.width=bench.clear_width=640;
  bench.height=bench.clear_height=480;bench.pitch=640*4;
  r.zeta_va=0;r.stencil_enable=0;r.color_mask=0x01010101;
  backend->clear(&bench,&r,0xF0,0xFF000000,0);synchronize();
  bench.clear_x=32;bench.clear_y=32;bench.clear_width=bench.clear_height=8;
  auto begin=std::chrono::steady_clock::now();
  for(unsigned i=0;i<2000;++i){backend->clear(&bench,&r,0xF0,0xFF000000+i,0);synchronize();}
  std::printf("snapshot 2000 partial completions: %.3f ms\n",
   std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
  CHECK(reinterpret_cast<uint32_t *>(memory.data()+bench.color_va)[34*640+34]==0xFF000000+1999);
  hash_memory();
 }
 std::printf("readback differential digest %016llX\n",static_cast<unsigned long long>(digest));
 std::printf("hardware renderer checks: %d failures\n",failures);return failures?1:0;
}

extern "C" void xbox_SetContiguousHostIo(void (*)(void *,size_t,int)){}
extern "C" void xbox_SetContiguousHostAccess(void (*)(void *,size_t)){}
