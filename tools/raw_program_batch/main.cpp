static void (*diagnostic_draw)(bool)=nullptr;
#include "batched.h"
#include <memory>
struct Diagnostic {
 Gpu &gpu;ComPtr<ID3D11Query> disjoint;std::vector<ComPtr<ID3D11Query>> times;unsigned used=0;
 static Diagnostic *active;
 Diagnostic(Gpu &g):gpu(g){D3D11_QUERY_DESC d{D3D11_QUERY_TIMESTAMP_DISJOINT,0};checked(g.device->CreateQuery(&d,&disjoint));
  d.Query=D3D11_QUERY_TIMESTAMP;for(unsigned i=0;i<2048;++i){ComPtr<ID3D11Query> q;checked(g.device->CreateQuery(&d,&q));times.push_back(q);}}
 static void stamp(bool){require(active&&active->used<active->times.size(),"timestamp capacity");active->gpu.context->End(active->times[active->used++].Get());}
 void begin(){used=0;active=this;diagnostic_draw=stamp;gpu.context->Begin(disjoint.Get());}
 void end(){diagnostic_draw=nullptr;gpu.context->End(disjoint.Get());}
 void report(bool candidate,double submit,double completion){
  D3D11_QUERY_DATA_TIMESTAMP_DISJOINT frequency{};checked(gpu.context->GetData(disjoint.Get(),&frequency,sizeof frequency,D3D11_ASYNC_GETDATA_DONOTFLUSH));
  require(!frequency.Disjoint&&frequency.Frequency&&used&&!(used&1),"invalid timestamp interval");
  std::vector<UINT64> values(used);for(unsigned i=0;i<used;++i){HRESULT hr=gpu.context->GetData(times[i].Get(),&values[i],8,D3D11_ASYNC_GETDATA_DONOTFLUSH);require(hr==S_OK,"timestamp not ready after completion");}
  double sum=0;for(unsigned i=0;i<used;i+=2){require(values[i+1]>=values[i],"timestamp reversed");sum+=double(values[i+1]-values[i])*1000/frequency.Frequency;}
  std::printf("{\"diagnostic\":true,\"candidate\":%u,\"draws\":%u,\"submit_wall_ms\":%.6f,\"completion_wall_ms\":%.6f,\"gpu_draw_intervals_ms\":%.6f,\"gpu_envelope_ms\":%.6f}\n",unsigned(candidate),used/2,submit,completion,sum,double(values.back()-values.front())*1000/frequency.Frequency);
 }
};
Diagnostic *Diagnostic::active=nullptr;
int main(int argc,char **argv)try{
 require(argc==3||(argc==4&&(std::string(argv[3])=="--diagnostic"||std::string(argv[3])=="--wall-diagnostic"||std::string(argv[3])=="--affinity-control")),"usage: raw_program_batch workload.bin programs.bin [--diagnostic|--wall-diagnostic|--affinity-control]");
 require(std::getenv("PUNISHER_GPU_SMALL_VERTEX_BUFFER")&&std::string(std::getenv("PUNISHER_GPU_SMALL_VERTEX_BUFFER"))=="1","qualified1MiB buffer required");
 auto draws=load(argv[1]);auto memory=reconstruct(draws);auto programs=load_programs(argv[2],draws);
 qualify(draws,memory.data());size_t points=0;for(auto &d:draws)points+=d.indices.size();
 Gpu gpu(points,programs);IndexedPrograms decoded(gpu,programs,4);RawPrograms raw(gpu,programs,4);
 if(argc==4&&std::string(argv[3])=="--diagnostic"){
  CpuPlacement placement;Diagnostic timing(gpu);std::vector<float> reference;
  for(unsigned order=0;order<4;++order){bool candidate=order==1||order==2;
   timing.begin();auto begin=Clock::now();gpu.begin();
   for(size_t i=0;i<draws.size();++i){if(candidate)raw.submit(draws[i],programs[i],memory.data());else decoded.submit(draws[i],programs[i],memory.data());}
   if(candidate)raw.flush();else decoded.flush();timing.end();auto submitted=Clock::now();gpu.finish();auto end=Clock::now();
   auto output=gpu.readback(points);if(!order)reference=output;else require(!differences(reference,output),"diagnostic output differs");
   timing.report(candidate,std::chrono::duration<double,std::milli>(submitted-begin).count(),std::chrono::duration<double,std::milli>(end-submitted).count());
  }return 0;
 }
 auto pass=[&](bool candidate){gpu.begin();for(size_t i=0;i<draws.size();++i){
   if(candidate)raw.submit(draws[i],programs[i],memory.data());else decoded.submit(draws[i],programs[i],memory.data());
  }if(candidate)raw.flush();else decoded.flush();gpu.finish();};
 if(argc==4){
  bool control=std::string(argv[3])=="--affinity-control";std::vector<float> reference;
  for(unsigned block=0;block<(control?4u:1u);++block){
  bool pinned=!control||block==1||block==2;std::unique_ptr<CpuPlacement> placement;
  if(pinned)placement=std::make_unique<CpuPlacement>();
  for(unsigned pair=0;pair<4;++pair)for(unsigned order=0;order<2;++order){bool candidate=bool(order^(pair&1));pass(candidate);
   struct Row{double submit,completion;};std::vector<Row> rows;
   for(unsigned n=0;n<8;++n){auto begin=Clock::now();gpu.begin();for(size_t i=0;i<draws.size();++i){if(candidate)raw.submit(draws[i],programs[i],memory.data());else decoded.submit(draws[i],programs[i],memory.data());}
    if(candidate)raw.flush();else decoded.flush();auto submitted=Clock::now();gpu.finish();auto end=Clock::now();rows.push_back({std::chrono::duration<double,std::milli>(submitted-begin).count(),std::chrono::duration<double,std::milli>(end-submitted).count()});}
   auto output=gpu.readback(points);if(reference.empty())reference=output;else require(!differences(reference,output),"wall diagnostic output differs");
   for(unsigned n=0;n<rows.size();++n)std::printf("{\"wall_diagnostic\":true,\"block\":%u,\"pinned\":%u,\"pair\":%u,\"candidate\":%u,\"sequence\":%u,\"submit_wall_ms\":%.6f,\"completion_wall_ms\":%.6f}\n",block,unsigned(pinned),pair,unsigned(candidate),n,rows[n].submit,rows[n].completion);
  }}return 0;
 }
 pass(false);auto reference=gpu.readback(points);pass(true);
 require(!differences(reference,gpu.readback(points)),"raw batched output differs");
 require(raw.draws==decoded.draws,"unequal batching in comparison");
 // Both constants and source bytes may change after submission, before upload.
 auto saved=programs[0].constants;auto original=memory;gpu.begin();
 raw.submit(draws[0],programs[0],memory.data());programs[0].constants.fill(0);
 for(auto &p:draws[0].packets){std::memset(memory.data()+p.position,0,20);std::memset(memory.data()+p.color,0,4);}
 raw.flush();gpu.finish();auto first=gpu.readback(draws[0].indices.size());
 require(!differences(std::vector<float>(reference.begin(),reference.begin()+first.size()),first),"borrowed source escaped ownership");
 memory=original;programs[0].constants=saved;
 // This fixture must detect corrupt state indexing and stale source snapshots.
 raw.broken=true;pass(true);require(differences(reference,gpu.readback(points))>0,"wrong state escaped");raw.broken=false;
 auto address=draws[0].packets[0].position;float changed=12345;std::memcpy(memory.data()+address,&changed,4);
 pass(true);require(differences(reference,gpu.readback(points))>0,"changed input escaped");
 pass(false);auto mutated=gpu.readback(points);pass(true);require(!differences(mutated,gpu.readback(points)),"fresh source mutation differs");memory=original;
 std::printf("qualification=pass components=%zu ownership=pass wrong_state=detected source_mutation=detected\n",reference.size());
 CpuPlacement placement;
 for(unsigned pair=0;pair<4;++pair)for(unsigned order=0;order<2;++order){bool candidate=bool(order^(pair&1));pass(candidate);
  raw.draws=raw.bytes=decoded.draws=decoded.bytes=0;auto begin=Clock::now();auto cpu=cpu_ticks();auto cyc=cycles();constexpr unsigned repeats=8;
  for(unsigned i=0;i<repeats;++i)pass(candidate);
  auto end=Clock::now();auto endcpu=cpu_ticks();auto endcyc=cycles();require(!differences(reference,gpu.readback(points)),"timed output differs");
  std::printf("{\"pair\":%u,\"candidate\":%u,\"passes\":%u,\"total_ms\":%.6f,\"thread_cpu_ms\":%.6f,\"cycles\":%llu,\"draws\":%llu,\"upload_bytes\":%llu}\n",pair,unsigned(candidate),repeats,std::chrono::duration<double,std::milli>(end-begin).count(),double(endcpu-cpu)/10000,endcyc-cyc,candidate?raw.draws:decoded.draws,candidate?raw.bytes:decoded.bytes);
 }
 std::puts("No native FPS claim: synthetic adjacency excludes pixel/resource/guest completion boundaries.");return 0;
}catch(const std::exception &e){std::fprintf(stderr,"ERROR: %s\n",e.what());return 1;}
