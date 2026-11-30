 {
  CHECK(fixed_draw!=nullptr);fixed_renderer_append(1);
  Nv2aSurface surface{};surface.color_va=0x80B00000;surface.width=surface.height=surface.clear_width=surface.clear_height=64;
  surface.pitch=256;surface.bytes_per_pixel=4;surface.aa_sx=surface.aa_sy=1;surface.format=0x28;
  Nv2aRenderState state{};state.color_mask=0x01010101;state.blend_src=1;state.blend_eq=0x8006;state.depth_func=0x201;
  Nv2aTexture textures[4]{};auto &tex=textures[0];tex.offset=0x80B10000;tex.width=tex.height=4;tex.pitch=16;tex.color=0x12;tex.addr_u=tex.addr_v=3;tex.levels=1;tex.filter=0x01010000;tex.valid=1;
  for(unsigned i=0;i<16;++i)word(tex.offset+4*i)=0xFF0000FF;
  backend->clear(&surface,&state,0xF0,0xFF000000,0);
  float constants[68][4]{};for(unsigned i=0;i<4;++i)constants[i][i]=1;constants[5][0]=constants[5][1]=1;
  float inputs[3][9][4]{};uint32_t indices[3]={0,1,2};
  Nv2aFixedBatch raw{};raw.constants=constants;raw.inputs=inputs;raw.indices=indices;raw.count=raw.vertex_count=3;raw.scale[0]=raw.scale[1]=raw.scale[3]=1;raw.legacy[0]=raw.legacy[1]=1;
  Nv2aBatch batch{};batch.state=&state;batch.texture=&tex;batch.textures=textures;
  auto triangle=[&](float x,float y){for(unsigned i=0;i<3;++i){inputs[i][0][0]=x+(i==1?16:0);inputs[i][0][1]=y+(i==2?16:0);inputs[i][0][2]=100;inputs[i][0][3]=1;inputs[i][2][3]=1;
    for(unsigned k=0;k<4;++k)inputs[i][3][k]=1;inputs[i][4][0]=inputs[i][4][1]=.5f;inputs[i][4][3]=1;uint32_t flags=9;std::memcpy(inputs[i][8],&flags,4);}
   CHECK(fixed_draw(&surface,&batch,&raw));};
  triangle(8,8);triangle(32,8);CHECK(fixed_renderer_append_hits()==1);
  // Mutation must flush the two blue draws before changing their GPU texture.
  for(unsigned i=0;i<16;++i)word(0xF0B10000+4*i)=0xFFFF0000;
  triangle(8,32);
  // No explicit finish: CPU alias reads must see pending renderer work.
  CHECK(word(0xF0B00000+10*256+10*4)==0xFF0000FF);
  CHECK(word(surface.color_va+10*256+34*4)==0xFF0000FF);
  CHECK(word(surface.color_va+34*256+10*4)==0xFFFF0000);
  // Native-I/O mutation must also prevent reusing stale texture state.
  CHECK(host_io!=nullptr);host_io(reinterpret_cast<void*>(offset+tex.offset),64,1);
  for(unsigned i=0;i<16;++i)word(tex.offset+4*i)=0xFF00FF00;
  host_io(reinterpret_cast<void*>(offset+tex.offset),64,0);triangle(32,32);
  CHECK(word(0xF0B00000+34*256+34*4)==0xFF00FF00);
  probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);
  std::printf("fixed append alias/texture/native-I/O checks: %d failures\n",failures);return failures?1:0;
 }
