// Included by the real D3D11 renderer harness. Expected texels use double
// precision signed-byte arithmetic and a unique 8x8 point-sampled lookup.
static void bump_guard(Nv2aSurface s,Nv2aRenderState r,unsigned kind) {
 Nv2aVertex v[3]{};Nv2aTexture tex[4]{};Nv2aCombiner rc{};
 Nv2aBatch b{};b.vertices=v;b.count=3;b.state=&r;b.textures=tex;b.combiner=&rc;
 if(kind==0)rc.stage_program=6;
 if(kind==1){rc.stage_program=6<<10;rc.other_stage_input=2<<16;}
 if(kind==2){rc.stage_program=6<<5;tex[1].cube=1;}
 if(kind==3)rc.stage_program=7<<5; // luminance remains unsupported
 backend->draw(&s,&b);
 std::fprintf(stderr,"ERROR: unsupported bump configuration was accepted\n");
}
static void bump_tests(Nv2aSurface s,Nv2aRenderState r,bool resident=false) {
 r.depth_test_enable=r.depth_write=0;r.zeta_va=0;
 Nv2aVertex v[3]{};v[0].x=4;v[0].y=4;v[1].x=28;v[1].y=4;v[2].x=4;v[2].y=28;
 for(auto &p:v){p.rhw=1;p.z=100;}
 Nv2aTexture tex[4]{};Nv2aCombiner rc{};
 Nv2aBatch b{};b.vertices=v;b.count=3;b.state=&r;b.textures=tex;b.combiner=&rc;
 uint32_t code[20]{};
 for(unsigned i=0;i<5;++i){unsigned attr=i?i+8:0;
  code[i*4+1]=(1u<<21)|(attr<<9)|0x1b;code[i*4+2]=2u<<26;
  code[i*4+3]=(15u<<12)|(1u<<11)|(attr<<3)|(i==4?1:0);
 }
 auto draw=[&](){
  if(!resident){backend->draw(&s,&b);return;}
  float inputs[3][16][4]{},constants[192][4]{};
  for(unsigned n=0;n<3;++n){inputs[n][0][0]=v[n].x;inputs[n][0][1]=v[n].y;
   inputs[n][0][2]=v[n].z;inputs[n][0][3]=1;
   for(unsigned st=0;st<4;++st)std::memcpy(inputs[n][9+st],v[n].texcoord[st],16);
  }
  Nv2aProgramBatch raw{};raw.program=code;raw.instructions=5;raw.constants=constants;
  raw.inputs=inputs;raw.count=3;raw.scale[0]=raw.scale[1]=raw.scale[3]=1;
  CHECK(program_draw!=nullptr);if(program_draw)CHECK(program_draw(&s,&b,&raw));
 };
 auto words=[&](unsigned offset){return reinterpret_cast<uint32_t*>(memory.data()+offset);};
 for(unsigned i=0;i<64;++i)words(0x80000)[i]=0x81000000|((i*3+1)<<16)|((i*2+2)<<8)|(i+3);
 auto lookup=[&](double x,double y){
  int u=int(std::floor(x*8)),w=int(std::floor(y*8));
  u=u<0?0:u>7?7:u;w=w<0?0:w>7?7:w;return words(0x80000)[w*8+u];
 };
 auto signed_byte=[](double n){return (n>=128?n-256:n)/127;};
 const float matrices[][4]={{0,0,0,0},{.31f,0,0,.27f},{0,.37f,-.23f,0},
                           {-.19f,.29f,.41f,-.17f},{.7f,-.9f,-.6f,.8f}};
 const unsigned channels[][2]={{0,0},{1,255},{64,192},{127,1},{128,127},{129,128},{192,64},{255,129}};
 unsigned cases=0,swapped=0,transposed=0,projected=0,zero_matrix=0;
 for(unsigned target=1;target<4;++target)for(unsigned input=0;input<target;++input)
 for(unsigned linear=0;linear<2;++linear)for(const auto &m:matrices)for(const auto &bg:channels) {
  rc={};rc.other_stage_input=target<2?0:input<<(16+4*(target-2));
  rc.final0=8+target;rc.final1=(0x18+target)<<8;
  for(unsigned st=0;st<4;++st){
   tex[st]={};tex[st].offset=0x81000+st*256;tex[st].width=tex[st].height=1;tex[st].pitch=4;
   tex[st].color=6;tex[st].valid=1;tex[st].addr_u=tex[st].addr_v=3;tex[st].levels=1;
   words(tex[st].offset)[0]=0xFF21EE44;
   rc.stage_program|=(st<target?1u:st==target?6u:0u)<<(st*5);
   for(auto &p:v){p.texcoord[st][0]=p.texcoord[st][1]=.5f;p.texcoord[st][3]=1;}
  }
  words(tex[input].offset)[0]=0xFF730000|(bg[1]<<8)|bg[0];
  tex[target].offset=0x80000;tex[target].width=tex[target].height=8;tex[target].pitch=32;
  tex[target].color=linear?0x12:6;
  const float scale=linear?8.0f:1.0f;
  for(unsigned k=0;k<4;++k)rc.bump_matrix[target][k]=m[k]*scale;
  for(auto &p:v){p.texcoord[target][0]=.371f*scale;p.texcoord[target][1]=.413f*scale;p.texcoord[target][3]=2;}
  double du=signed_byte(bg[0]),dv=signed_byte(bg[1]);
  double x=double(.371f)+m[0]*du+m[2]*dv,y=double(.413f)+m[1]*du+m[3]*dv;
  uint32_t expected=lookup(x,y);
  draw();synchronize();
  if(pixel(12,12)!=expected){std::fprintf(stderr,"bump case %u stage=%u input=%u linear=%u B/G=%u/%u expected=%08X actual=%08X\n",
    cases,target,input,linear,bg[0],bg[1],expected,pixel(12,12));++failures;}
  swapped+=expected!=lookup(.371+m[0]*dv+m[2]*du,.413+m[1]*dv+m[3]*du);
  transposed+=expected!=lookup(.371+m[0]*du+m[1]*dv,.413+m[2]*du+m[3]*dv);
  projected+=expected!=lookup(x/2,y/2);zero_matrix+=expected!=lookup(.371,.413);++cases;
 }
 CHECK(cases==480);CHECK(swapped>100&&transposed>100&&projected>100&&zero_matrix>100);
 // Filter before signed conversion, including a fractional byte value and a
 // filter crossing the 127/128 discontinuity. No extra quantization/clamping.
 rc={};rc.stage_program=1|(6<<5);rc.final0=9;rc.final1=0x1900;rc.bump_matrix[1][0]=.25f;
 tex[0]={};tex[0].offset=0x82000;tex[0].width=2;tex[0].height=1;tex[0].pitch=8;
 tex[0].color=6;tex[0].valid=1;tex[0].levels=1;tex[0].addr_u=tex[0].addr_v=3;tex[0].filter=0x02020000;
 tex[1]=tex[0];tex[1].offset=0x80000;tex[1].width=tex[1].height=8;tex[1].pitch=32;tex[1].filter=0;
 for(auto &p:v){p.texcoord[0][0]=.5f;p.texcoord[0][1]=.5f;p.texcoord[0][3]=1;
  p.texcoord[1][0]=.371f;p.texcoord[1][1]=.413f;p.texcoord[1][3]=-3;}
 for(const auto &pair:std::vector<std::array<unsigned,2>>{{0,127},{127,129}}){
  words(0x82000)[0]=0xFF000000|pair[0];words(0x82000)[1]=0xFF000000|pair[1];
  draw();synchronize();
  CHECK(pixel(12,12)==lookup(.371+.25*signed_byte((pair[0]+pair[1])/2.0),.413));
 }
 // Two queued draws own separate matrices; later caller edits cannot alter
 // either. This exercises batch splitting and the optional constant cache.
 tex[0].width=tex[0].height=1;tex[0].pitch=4;tex[0].filter=0;words(0x82000)[0]=0xFF00007F;
 rc.bump_matrix[1][0]=0;draw();
 for(auto &p:v)p.x+=32;rc.bump_matrix[1][0]=.375f;draw();
 rc={};synchronize();CHECK(pixel(12,12)==lookup(.371,.413));CHECK(pixel(44,12)==lookup(.746,.413));
 // A palette edit without a descriptor change or synchronization must also
 // flush the earlier bump draw before replacing the sampled source texture.
 rc.stage_program=1|(6<<5);rc.final0=9;rc.final1=0x1900;rc.bump_matrix[1][0]=.25f;
 tex[0].color=0xB;tex[0].palette=0x83000;memory[tex[0].offset]=7;words(0x83000)[7]=0xFF00007F;
 for(auto &p:v)p.x-=32;draw();
 words(0x83000)[7]=0xFF000081;for(auto &p:v)p.x+=32;draw();synchronize();
 CHECK(pixel(12,12)==lookup(.621,.413));CHECK(pixel(44,12)==lookup(.121,.413));
 std::printf("bump mapping: %u texel cases, 2 filtered cases, matrix/palette queue ownership; negative predictions channel=%u transpose=%u projection=%u zero=%u; failures=%d\n",
  cases,swapped,transposed,projected,zero_matrix,failures);
}
