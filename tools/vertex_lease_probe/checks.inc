 if(std::getenv("PUNISHER_VERTEX_LEASE_TEST")) {
  unsigned long long stamps[4]{},prior;unsigned count=0;
  auto begin=[&](unsigned va,unsigned bytes=64){return probe_input_begin(va,bytes,stamps,4,&count);};
  auto end=[&](void *lease){CHECK(lease!=nullptr);if(lease)probe_input_end(lease);};
  CHECK(!begin(0x10000));CHECK(!begin(0x83FFFFFF,2));CHECK(!begin(0x80300000,0));
  CHECK(!begin(0x80300000,5*4096));
  word(0x80300020)=0x11223344;
  void *lease=begin(0x80300020);CHECK(lease&&count==1);prior=stamps[0];
  CHECK(word(0x80300020)==0x11223344);end(lease);
  lease=begin(0xF0300020);CHECK(lease&&stamps[0]==prior);end(lease);
  word(0x80300020)=0x22334455;lease=begin(0x80300020);CHECK(lease&&stamps[0]>prior);prior=stamps[0];end(lease);
  word(0xF0300020)=0x33445566;lease=begin(0x80300020);CHECK(lease&&stamps[0]>prior);prior=stamps[0];end(lease);
  lease=begin(0x80400000);end(lease);word(0x80400000)=1;
  lease=begin(0x80300020);CHECK(lease&&stamps[0]==prior);end(lease);
  CHECK(host_io!=nullptr);host_io(reinterpret_cast<void*>(offset+0xF0300020),64,1);
  CHECK(!begin(0x80300020));word(0xF0300020)=0x44556677;
  host_io(reinterpret_cast<void*>(offset+0xF0300020),64,0);
  lease=begin(0x80300020);CHECK(lease&&stamps[0]>prior);prior=stamps[0];
  unsigned before_fault=probe_fault_count();std::atomic<bool> done{false};
  std::thread writer([&]{word(0xF0300020)=0x55667788;done=true;});
  auto deadline=GetTickCount64()+5000;
  while(probe_fault_count()==before_fault&&GetTickCount64()<deadline)Sleep(1);
  CHECK(probe_fault_count()>before_fault);CHECK(!done.load());CHECK(word(0x80300020)==0x44556677);
  end(lease);
  while(!done.load()&&GetTickCount64()<deadline)Sleep(1);
  if(!done.load()){std::fprintf(stderr,"writer did not resume\n");std::abort();}
  writer.join();lease=begin(0x80300020);CHECK(lease&&stamps[0]>prior&&word(0x80300020)==0x55667788);end(lease);
  // A pending native operation retires the page, even after its lease is gone.
  lease=begin(0x80500000);end(lease);
  host_io(reinterpret_cast<void*>(offset+0x80500000),64,1);
  host_io(reinterpret_cast<void*>(offset+0x80500000),64,-1);CHECK(!begin(0x80500000));
  // A guest-requested protection is not overridden to enable this cache.
  DWORD old=0;CHECK(punisher_host_protect(reinterpret_cast<void*>(offset+0x80700000),4096,PAGE_READONLY,&old));
  CHECK(!begin(0x80700000));MEMORY_BASIC_INFORMATION info{};
  CHECK(VirtualQuery(reinterpret_cast<void*>(offset+0x80700000),&info,sizeof info));CHECK(info.Protect==PAGE_READONLY);
  CHECK(punisher_host_protect(reinterpret_cast<void*>(offset+0x80700000),4096,PAGE_READWRITE,&old));
  // GPU writes through the renderer's private view must exclude the input page.
  lease=begin(0x80600000);end(lease);
  Nv2aSurface surface{};surface.color_va=0x80600000;surface.width=surface.height=surface.clear_width=surface.clear_height=16;
  surface.pitch=64;surface.bytes_per_pixel=4;surface.aa_sx=surface.aa_sy=1;surface.format=0x28;
  Nv2aRenderState state{};state.color_mask=0x01010101;
  backend->clear(&surface,&state,0xF0,0xFFABCDEF,0);CHECK(!begin(0xF0600000));sync_gpu();CHECK(word(0x80600000)==0xFFABCDEF);
  host_access(reinterpret_cast<void*>(offset+0x80300020),64);CHECK(!begin(0x80300020));
  probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);
  std::printf("input read leases: physical/tiled writes, unrelated writes, native I/O, blocked writer, pending retirement, guest protection and GPU ownership; failures=%d\n",failures);
  return failures?1:0;
 }
