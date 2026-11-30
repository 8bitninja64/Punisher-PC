#include <fstream>
#include <string>
extern "C" void mixed_reset();
extern "C" void mixed_report();
extern "C" void mixed_complete();
extern "C" void mixed_flush();
static int mixed_probe(const char *path){
 struct Op{char kind;unsigned count,vertices,stride;};std::vector<Op> ops;
 std::ifstream file(path);Op op{};while(file>>op.kind>>op.count>>op.vertices>>op.stride){
  if((op.kind!='O'&&op.kind!='R'&&op.kind!='C'&&op.kind!='F')||op.count>65532||op.vertices>65536)return 92;
  if(op.kind=='O'&&(!op.count||op.count%3||op.stride!=128))return 92;
  if(op.kind=='R'&&(!op.count||!op.vertices||op.stride%16||op.stride<32||op.stride>160))return 92;
  ops.push_back(op);
 }
 if(!file.eof()||ops.empty()||ops.size()>400)return 92;
 Nv2aSurface s{};s.color_va=0x100000;s.width=s.height=s.clear_width=s.clear_height=64;s.pitch=256;s.bytes_per_pixel=4;s.aa_sx=s.aa_sy=1;s.format=0x28;
 Nv2aRenderState state{};state.color_mask=0x01010101;state.blend_src=1;state.blend_eq=0x8006;
 std::vector<Nv2aVertex> vertices(65536);std::vector<std::array<float,64>> input(65536);std::vector<uint32_t> indices(65536);
 for(unsigned i=0;i<65536;++i){auto&v=vertices[i];v.x=i%3==1?10:8;v.y=i%3==2?10:8;v.rhw=1;v.z=100;for(float &c:v.color0)c=1;
  input[i].fill(1);input[i][0]=v.x;input[i][1]=v.y;input[i][2]=100;input[i][3]=1;
 }
 float constants[192][4]{};Nv2aBatch b{};b.state=&state;
 auto frame=[&](){
  for(auto o:ops){
   if(o.kind=='C'){mixed_complete();continue;}
   if(o.kind=='F'){mixed_flush();continue;}
   if(o.kind=='O'){b.vertices=vertices.data();b.count=o.count;backend->draw(&s,&b);}
   else{
    unsigned attrs=o.stride/16;uint32_t code[40]{};
    for(unsigned a=0;a<attrs;++a){code[a*4+1]=(1u<<21)|(a<<9)|0x1b;code[a*4+2]=2u<<26;code[a*4+3]=(15u<<12)|(1u<<11)|((a?3u:0u)<<3)|(a+1==attrs?1:0);}
    for(unsigned i=0;i<o.count;++i)indices[i]=i%o.vertices;
    Nv2aProgramBatch raw{};raw.program=code;raw.instructions=attrs;raw.constants=constants;raw.inputs=reinterpret_cast<const float (*)[16][4]>(input.data());raw.indices=indices.data();raw.vertex_count=o.vertices;raw.count=o.count;
    raw.scale[0]=raw.scale[1]=raw.scale[3]=raw.legacy[0]=raw.legacy[1]=1;b.vertices=nullptr;b.count=0;
    if(!program_draw(&s,&b,&raw))return false;
   }
   submit_draw(); // Each recorded draw is already a flush boundary.
  }
  synchronize();return true;
 };
 backend->clear(&s,&state,0xF0,0xff102030,0);synchronize();
 for(unsigned n=0;n<3;++n)if(!frame())return 93;synchronize();mixed_reset();
 auto begin=std::chrono::steady_clock::now();
 for(unsigned n=0;n<24;++n)if(!frame())return 93;synchronize();
 double wall=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();mixed_report();
 unsigned visible=0;uint64_t hash=14695981039346656037ull;auto pixels=reinterpret_cast<const uint32_t*>(memory.data()+s.color_va);
 for(unsigned i=0;i<4096;++i){visible+=pixels[i]!=0xff102030;hash=(hash^pixels[i])*1099511628211ull;}
 std::printf("MIXED frames=24 wall_ms=%.6f visible=%u digest=%016llx\n",wall,visible,hash);return visible?0:94;
}
