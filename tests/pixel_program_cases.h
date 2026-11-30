// Optional private-asset fixture. Reads a PSB0 D3DPIXELSHADERDEF without
// embedding any game program in the public test executable or repository.
static void pixel_program_tests(const char *path,Nv2aSurface s,Nv2aRenderState r) {
 unsigned char bytes[245]{};FILE *file=std::fopen(path,"rb");
 if(!file){std::fprintf(stderr,"pixel fixture: cannot open %s\n",path);++failures;return;}
 size_t size=std::fread(bytes,1,sizeof bytes,file);bool read_ok=!std::ferror(file);std::fclose(file);
 if(!read_ok||size!=244||std::memcmp(bytes,"PSB0",4)){
  std::fprintf(stderr,"pixel fixture: invalid PSB0 shape\n");++failures;return;
 }
 uint32_t d[60];std::memcpy(d,bytes+4,sizeof d);Nv2aCombiner definition{};
 for(unsigned st=0;st<8;++st){definition.alpha_icw[st]=d[st];definition.factor0[st]=d[10+st];
  definition.factor1[st]=d[18+st];definition.alpha_ocw[st]=d[26+st];
  definition.color_icw[st]=d[34+st];definition.color_ocw[st]=d[45+st];}
 definition.final0=d[8];definition.final1=d[9];definition.final_c0=d[43];definition.final_c1=d[44];
 definition.control=d[53];definition.stage_program=d[54];definition.other_stage_input=d[56];
 bool supported=(d[53]&255)<=8&&d[55]==0;
 for(unsigned st=0;st<4;++st){unsigned mode=(d[54]>>(st*5))&31;
  supported&=mode==0||mode==1||mode==6||mode==16;
  if(mode==6||mode==16){unsigned input=st<2?0:(d[56]>>(16+4*(st-2)))&15;supported&=st>0&&input<st;}
 }
 if(!supported){std::fprintf(stderr,"pixel fixture: unsupported definition\n");++failures;return;}
 r.depth_test_enable=r.depth_write=0;r.zeta_va=0;
 Nv2aVertex vertices[3]{};vertices[0].x=4;vertices[0].y=4;vertices[1].x=60;vertices[1].y=4;vertices[2].x=4;vertices[2].y=60;
 Nv2aTexture tex[4]{};
 for(unsigned st=0;st<4;++st){tex[st].offset=0x90000+st*0x1000;tex[st].width=tex[st].height=8;
  tex[st].pitch=32;tex[st].color=6;tex[st].levels=tex[st].valid=1;tex[st].addr_u=tex[st].addr_v=3;}
 Nv2aCombiner rc{};Nv2aBatch batch{};batch.state=&r;batch.vertices=vertices;batch.count=3;
 batch.textures=tex;batch.combiner=&rc;batch.clip_plane_mode=d[42];batch.fog_color=0xFF7F4F2F;
 uint32_t seed=0xE343AC71;auto next=[&](){seed=seed*1664525u+1013904223u;return seed;};
 auto unit=[&](){return float((next()>>16)&255)/255;};
 auto sample=[&](unsigned st,double u,double v,float *out){
  int x=int(std::floor(u*8)),y=int(std::floor(v*8));x=x<0?0:x>7?7:x;y=y<0?0:y>7?7:y;
  uint32_t color=reinterpret_cast<uint32_t*>(memory.data()+tex[st].offset)[y*8+x];
  const unsigned shifts[]={16,8,0,24};for(unsigned c=0;c<4;++c)out[c]=float((color>>shifts[c])&255)/255;
 };
 unsigned failed=0;std::vector<uint32_t> observed;
 for(unsigned iteration=0;iteration<64;++iteration){
  rc=definition;
  // Case zero retains embedded constants. Later cases vary the runtime inputs
  // without changing the program's instructions, mappings or stage selection.
  if(iteration){for(unsigned st=0;st<8;++st){rc.factor0[st]=next();rc.factor1[st]=next();}
   rc.final_c0=next();rc.final_c1=next();}
  for(unsigned st=0;st<4;++st){auto pixels=reinterpret_cast<uint32_t*>(memory.data()+tex[st].offset);
   for(unsigned n=0;n<64;++n)pixels[n]=next();
   for(unsigned c=0;c<4;++c)rc.bump_matrix[st][c]=(unit()-.5f)*.8f;
  }
  auto &v=vertices[0];v.rhw=1;v.z=100;v.fog=unit();
  for(unsigned c=0;c<4;++c){v.color0[c]=unit();v.color1[c]=unit();}
  for(auto &tc:v.texcoord){tc[0]=unit();tc[1]=unit();tc[2]=0;tc[3]=.75f+unit();}
  for(unsigned i=1;i<3;++i){float x=vertices[i].x,y=vertices[i].y;vertices[i]=v;vertices[i].x=x;vertices[i].y=y;}
  float sampled[4][4]{};
  for(unsigned st=0;st<4;++st){unsigned mode=(rc.stage_program>>(st*5))&31;
   if(!mode){sampled[st][3]=1;continue;}
   const float *tc=v.texcoord[st];double u=tc[0]/tc[3],w=tc[1]/tc[3];
   if(mode==6||mode==16){unsigned input=st<2?0:(rc.other_stage_input>>(16+4*(st-2)))&15;
    const float *prior=sampled[input];
    if(mode==16){u=prior[1];w=prior[2];}
    else {auto signed_byte=[](double value){value*=255;return (value>=128?value-256:value)/127;};
     double du=signed_byte(prior[2]),dv=signed_byte(prior[1]);const float *m=rc.bump_matrix[st];
     u=tc[0]+m[0]*du+m[2]*dv;w=tc[1]+m[1]*du+m[3]*dv;}
   }
   sample(st,u,w,sampled[st]);
  }
  const float fog[]={47.0f/255,79.0f/255,127.0f/255,v.fog};float expected[4];
  nv2a_rc_eval(&rc,v.color0,v.color1,fog,sampled,expected);
  backend->draw(&s,&batch);synchronize();uint32_t result=pixel(12,12);observed.push_back(result);
  const unsigned shifts[]={16,8,0,24};bool mismatch=false;
  for(unsigned c=0;c<4;++c){int wanted=int(expected[c]*255+.5f),actual=int((result>>shifts[c])&255);
   if(std::abs(wanted-actual)>1){if(failed<8)std::fprintf(stderr,"pixel program %s case %u channel %u expected=%d actual=%d\n",path,iteration,c,wanted,actual);mismatch=true;}}
  if(mismatch){++failed;++failures;}
 }
 unsigned changes=0;for(size_t i=1;i<observed.size();++i)changes+=observed[i]!=observed[i-1];CHECK(changes>0);
 std::printf("pixel program %s: 64 CPU/GPU cases, %u output changes, %u mismatches\n",path,changes,failed);
}
