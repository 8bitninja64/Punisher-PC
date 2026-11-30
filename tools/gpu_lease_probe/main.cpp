#include "gpu_base.h"
extern "C" void *probe_input_begin(unsigned,unsigned,unsigned long long*,unsigned,unsigned*);
extern "C" void probe_input_end(void*);
struct Lease {
 void *a=nullptr,*b=nullptr;
 ~Lease(){if(b)probe_input_end(b);if(a)probe_input_end(a);}
};
struct GpuEntry {
 std::vector<uint32_t> key;
 std::vector<unsigned long long> versions;
 ComPtr<ID3D11Buffer> buffer;
};
struct GpuCache {
 std::array<GpuEntry,4096> entries;
 std::vector<ComPtr<ID3D11Buffer>> retired;
 std::vector<uint32_t> key;
 std::vector<float> decoded;
 std::array<unsigned long long,32768> versions{};
 size_t allocated=0;uint64_t hits=0,misses=0;
 void reset(Gpu &gpu){require(gpu.complete,"cache reset before GPU completion");for(auto &e:entries)e=GpuEntry{};retired.clear();allocated=0;}
 void submit(Gpu &gpu,const Draw &draw,const CapturedProgram &program,uint8_t *memory,bool force_stale=false){
  key.clear();uint64_t hash=1469598103934665603ull;uint32_t lo=~0u,hi=0,clo=~0u,chi=0;
  auto add=[&](uint32_t v){key.push_back(v);hash=(hash^v)*1099511628211ull;};
  add(UINT(draw.packets.size()));add(UINT(draw.indices.size()));
  for(auto &p:draw.packets){add(p.position);add(p.color);lo=std::min(lo,p.position);hi=std::max(hi,p.position+20);clo=std::min(clo,p.color);chi=std::max(chi,p.color+4);}
  for(auto i:draw.indices)add(i);
  Lease lease;unsigned na=0,nb=0;
  lease.a=probe_input_begin(0x80000000u+lo,hi-lo,versions.data(),16384,&na);
  lease.b=probe_input_begin(0x80000000u+clo,chi-clo,versions.data()+na,16384,&nb);
  require(lease.a&&lease.b,"fixture input lease declined; native would require fallback");
  auto &entry=entries[hash%entries.size()];
  bool hit=entry.buffer&&entry.key==key&&(force_stale||(entry.versions.size()==na+nb&&std::equal(entry.versions.begin(),entry.versions.end(),versions.begin())));
  if(hit)++hits;
  else {
   ++misses;decoded.resize(draw.packets.size()*12);
   for(size_t i=0;i<draw.packets.size();++i)reference_decode_split(memory,draw.packets[i].position,draw.packets[i].color,decoded.data()+i*12);
   size_t bytes=decoded.size()*4;require(allocated+bytes<=64u*1024u*1024u,"GPU cache ownership capacity exceeded");
   D3D11_BUFFER_DESC desc{};desc.ByteWidth=UINT(bytes);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
   D3D11_SUBRESOURCE_DATA data{};data.pSysMem=decoded.data();ComPtr<ID3D11Buffer> fresh;
   checked(gpu.device->CreateBuffer(&desc,&data,&fresh));
   if(entry.buffer)retired.push_back(entry.buffer); // Old queued draws keep their exact version.
   entry.buffer=std::move(fresh);entry.key=key;entry.versions.assign(versions.begin(),versions.begin()+na+nb);allocated+=bytes;
   gpu.vertex_upload_bytes+=bytes;++gpu.vertex_upload_calls;
  }
  UINT stride=48,offset=0;gpu.context->IASetInputLayout(gpu.layout.Get());gpu.context->IASetVertexBuffers(0,1,entry.buffer.GetAddressOf(),&stride,&offset);
  gpu.upload(gpu.indices.Get(),draw.indices.data(),draw.indices.size()*4);gpu.index_upload_bytes+=draw.indices.size()*4;
  gpu.upload(gpu.constants.Get(),program.constants.data(),3072);gpu.context->VSSetShader(gpu.programs.at(program.words).shader[0].Get(),nullptr,0);
  gpu.context->DrawIndexed(UINT(draw.indices.size()),0,0);
 }
};
extern "C" int run_gpu_lease(const char *path,const char *program_path,void *physical)try{
 require(program_path,"missing programs path");auto draws=load(path);auto source=reconstruct(draws);auto memory=static_cast<uint8_t*>(physical);
 // Populate only captured bytes; do not overwrite the alias fixture's other resources.
 for(auto &d:draws)for(auto &p:d.packets){std::memcpy(memory+p.position,source.data()+p.position,20);std::memcpy(memory+p.color,source.data()+p.color,4);}
 auto programs=load_programs(program_path,draws);size_t points=0;for(auto &d:draws)points+=d.indices.size();
 Gpu gpu(points,programs);OwnedInputAtlas unused(1u<<18,1u<<18);Sink sink;std::vector<float> reference;
 auto pass=[&](GpuCache *cache){gpu.begin();for(size_t i=0;i<draws.size();++i){if(cache)cache->submit(gpu,draws[i],programs[i],memory);else gpu.submit(draws[i],programs[i],memory,unused,sink,false);}gpu.finish();};
 pass(nullptr);reference=gpu.readback(points);GpuCache cache;pass(&cache);require(!differences(reference,gpu.readback(points)),"cold GPU cache output differs");
 pass(&cache);require(cache.hits>0&&!differences(reference,gpu.readback(points)),"warm GPU cache output differs");
 // Mutate while earlier draws are queued. Old immutable buffers must survive replacement.
 auto &d=draws.front();float original;std::memcpy(&original,memory+d.packets[0].position,4);std::vector<float> mutation;
 for(unsigned mode=0;mode<3;++mode){cache.reset(gpu);gpu.begin();
  if(!mode)gpu.submit(d,programs[0],memory,unused,sink,false);else cache.submit(gpu,d,programs[0],memory);
  bool refused=false;try{cache.reset(gpu);}catch(const std::runtime_error&){refused=true;}require(refused,"early cache reset accepted");
  float value=original+13;std::memcpy(memory+d.packets[0].position,&value,4);
  if(!mode)gpu.submit(d,programs[0],memory,unused,sink,false);else cache.submit(gpu,d,programs[0],memory,mode==2);
  std::memcpy(memory+d.packets[0].position,&original,4);gpu.finish();auto actual=gpu.readback(d.indices.size()*2);
  if(!mode)mutation=actual;else if(mode==1)require(!differences(mutation,actual),"GPU queued mutation differs");else require(differences(mutation,actual)>0,"stale generation negative escaped");
 }
 std::printf("gpu_lease qualification=pass draws=%zu output_floats=%zu queued_mutation=pass early_reset=rejected stale_negative=detected\n",draws.size(),reference.size());
 CpuPlacement placement;
 for(unsigned cold=0;cold<2;++cold)for(unsigned pair=0;pair<4;++pair)for(unsigned order=0;order<2;++order){unsigned mode=order^(pair&1);cache.reset(gpu);pass(mode?&cache:nullptr);
  gpu.vertex_upload_bytes=gpu.index_upload_bytes=gpu.vertex_upload_calls=0;cache.hits=cache.misses=0;auto start=Clock::now();auto cpu=cpu_ticks();double submit=0;constexpr unsigned repeats=4;
  for(unsigned repeat=0;repeat<repeats;++repeat){auto begin=Clock::now();if(cold&&mode)cache.reset(gpu);gpu.begin();for(size_t i=0;i<draws.size();++i){if(mode)cache.submit(gpu,draws[i],programs[i],memory);else gpu.submit(draws[i],programs[i],memory,unused,sink,false);}submit+=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();gpu.finish();}
  auto end=Clock::now();auto endcpu=cpu_ticks();require(!differences(reference,gpu.readback(points)),"timed GPU output differs");
  std::printf("{\"cold\":%u,\"pair\":%u,\"candidate\":%u,\"passes\":%u,\"submit_ms\":%.6f,\"total_ms\":%.6f,\"thread_cpu_ms\":%.6f,\"hits\":%llu,\"misses\":%llu,\"vertex_upload_bytes\":%llu,\"vertex_upload_calls\":%llu}\n",cold,pair,mode,repeats,submit,std::chrono::duration<double,std::milli>(end-start).count(),double(endcpu-cpu)/10000,cache.hits,cache.misses,gpu.vertex_upload_bytes,gpu.vertex_upload_calls);
 }
 return 0;
}catch(const std::exception&e){std::fprintf(stderr,"GPU lease ERROR: %s\n",e.what());return 1;}
