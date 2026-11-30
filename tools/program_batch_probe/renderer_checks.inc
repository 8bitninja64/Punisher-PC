 {
  CHECK(program_draw!=nullptr);
  const bool enabled=std::getenv("PUNISHER_PROGRAM_BATCH")!=nullptr;
  Nv2aSurface surface{};surface.color_va=0x80B00000;surface.width=surface.height=surface.clear_width=surface.clear_height=64;surface.pitch=256;surface.bytes_per_pixel=4;surface.aa_sx=surface.aa_sy=1;surface.format=0x28;
  Nv2aRenderState state{};state.color_mask=0x01010101;state.blend_src=1;state.blend_eq=0x8006;state.depth_func=0x201;
  Nv2aTexture textures[4]{};auto &tex=textures[0];tex.offset=0x80B10000;tex.width=tex.height=4;tex.pitch=16;tex.color=0x12;tex.addr_u=tex.addr_v=3;tex.levels=1;tex.filter=0x01010000;tex.valid=1;
  auto color=[&](uint32_t va,uint32_t value){for(unsigned i=0;i<16;++i)word(va+i*4)=value;};
  color(tex.offset,0xFF0000FF);backend->clear(&surface,&state,0xF0,0xFF000000,0);
  uint32_t code[12]={0,(3u<<21)|0x1b,(2u<<26)|(0x1b<<2),(3u<<28)|(15u<<12)|(1u<<11),
   0,(1u<<21)|(1u<<9)|0x1b,2u<<26,(15u<<12)|(1u<<11)|(3u<<3),
   0,(1u<<21)|(2u<<9)|0x1b,2u<<26,(15u<<12)|(1u<<11)|(9u<<3)|1};
  float constants[192][4]{},inputs[3][3][4]{};uint32_t indices[3]={0,1,2};
  Nv2aProgramBatch raw{};raw.program=code;raw.instructions=3;raw.constants=constants;raw.compact_inputs=&inputs[0][0][0];raw.input_mask=7;raw.indices=indices;raw.count=raw.vertex_count=3;
  raw.scale[0]=raw.scale[1]=raw.scale[3]=raw.legacy[0]=raw.legacy[1]=1;
  Nv2aBatch batch{};batch.state=&state;batch.texture=&tex;batch.textures=textures;
  unsigned constant_row=0;
  auto triangle=[&](float x,float y,float extent=16){std::memset(inputs,0,sizeof inputs);std::memset(constants,0,sizeof constants);constants[constant_row][0]=x;constants[constant_row][1]=y;
   for(unsigned i=0;i<3;++i){inputs[i][0][0]=8+(i==1?extent:0);inputs[i][0][1]=8+(i==2?extent:0);inputs[i][0][2]=100;inputs[i][0][3]=1;for(auto &v:inputs[i][1])v=1;inputs[i][2][0]=inputs[i][2][1]=.5f;inputs[i][2][3]=1;}
   CHECK(program_draw(&surface,&batch,&raw));std::memset(inputs,0,sizeof inputs);constants[0][0]=-4096;};
  auto pixel=[&](unsigned x,unsigned y){return word(0xF0B00000+y*256+x*4);};
  unsigned long long appends=0,flushes=0;
  triangle(0,0);triangle(24,0);program_batch_stats(&appends,&flushes);CHECK(appends==(enabled?1:0));
  // Invalid input must be rejected without consuming it or overwriting pending draws.
  raw.count=0;CHECK(!program_draw(&surface,&batch,&raw));raw.count=3;indices[2]=3;CHECK(!program_draw(&surface,&batch,&raw));indices[2]=2;
  color(0xF0B10000,0xFFFF0000);triangle(0,24);
  CHECK(pixel(10,10)==0xFF0000FF);CHECK(pixel(34,10)==0xFF0000FF);CHECK(pixel(10,34)==0xFFFF0000);
  CHECK(host_io!=nullptr);host_io(reinterpret_cast<void*>(offset+tex.offset),64,1);color(tex.offset,0xFF00FF00);host_io(reinterpret_cast<void*>(offset+tex.offset),64,0);triangle(24,24);
  CHECK(pixel(34,34)==0xFF00FF00);
  // Four-state capacity, source ownership and implicit readback after the fifth draw.
  backend->clear(&surface,&state,0xF0,0xFF000000,0);color(tex.offset,0xFFFFFFFF);
  for(unsigned i=0;i<5;++i)triangle(float(i*10),0,8);
  for(unsigned i=0;i<5;++i)CHECK(pixel(10+i*10,10)==0xFFFFFFFF);
  // Preserve the original coalescing of equal constants, even beyond table capacity.
  backend->clear(&surface,&state,0xF0,0xFF000000,0);
  unsigned long long before_appends=0,before_flushes=0;program_batch_stats(&before_appends,&before_flushes);
  for(unsigned i=0;i<8;++i)triangle(0,0);
  sync_gpu();program_batch_stats(&appends,&flushes);
  if(enabled){CHECK(appends-before_appends==7);CHECK(flushes-before_flushes==1);}
  CHECK(pixel(10,10)==0xFFFFFFFF);
  // Geometry-state changes, program changes and actual completion ticket.
  backend->clear(&surface,&state,0xF0,0xFF000000,0);triangle(0,0);raw.scale[0]=2;triangle(12,0);raw.scale[0]=1;
  unsigned long long ticket=probe_renderer_enqueue_completion();CHECK(ticket!=0);probe_renderer_wait_completion(ticket);
  CHECK(pixel(10,10)==0xFFFFFFFF);CHECK(pixel(42,10)==0xFFFFFFFF);
  backend->clear(&surface,&state,0xF0,0xFF000000,0);triangle(0,0);
  code[1]|=1u<<13;constant_row=1;triangle(24,24);code[1]&=~(1u<<13);constant_row=0;
  CHECK(pixel(10,10)==0xFFFFFFFF);CHECK(pixel(34,34)==0xFFFFFFFF);CHECK(pixel(34,10)==0xFF000000);
  // Target and ordinary clear operations cannot overtake pending programmable work.
  triangle(0,24);Nv2aSurface other=surface;other.color_va=0x80B20000;backend->clear(&other,&state,0xF0,0xFF112233,0);
  CHECK(pixel(10,34)==0xFFFFFFFF);CHECK(word(other.color_va)==0xFF112233);
  program_batch_stats(&appends,&flushes);if(enabled){CHECK(appends>=4);CHECK(flushes>=6);}
  std::printf("program batch boundary checks: failures=%d appends=%llu flushes=%llu enabled=%u\n",failures,appends,flushes,unsigned(enabled));
  probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);return failures?1:0;
 }
