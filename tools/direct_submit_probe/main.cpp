#include "batch_base.h"
#include "timing.h"
int main(int argc,char **argv)try{
 require(argc==3||(argc==4&&std::string(argv[3])=="--timing"),"usage: direct_submit_probe workload.bin programs.bin [--timing]");
 require(std::getenv("PUNISHER_GPU_SMALL_VERTEX_BUFFER")&&std::string(std::getenv("PUNISHER_GPU_SMALL_VERTEX_BUFFER"))=="1","qualified1MiB reference required");
 auto draws=load(argv[1]);auto memory=reconstruct(draws);auto programs=load_programs(argv[2],draws);size_t points=0;
 for(auto &d:draws)points+=d.indices.size();Gpu gpu(points,programs);IndexedPrograms batch(gpu,programs,4);
 double submission_ms=0,completion_ms=0;
 auto pass=[&](bool direct,bool cpu){auto start=Clock::now();batch.direct=direct;batch.cpu_only=cpu;if(!cpu)gpu.begin();for(size_t i=0;i<draws.size();++i)batch.submit(draws[i],programs[i],memory.data());batch.flush();auto submitted=Clock::now();if(!cpu)gpu.finish();auto end=Clock::now();submission_ms+=std::chrono::duration<double,std::milli>(submitted-start).count();completion_ms+=std::chrono::duration<double,std::milli>(end-submitted).count();};
 pass(false,false);auto reference=gpu.readback(points);pass(true,false);require(!differences(reference,gpu.readback(points)),"GPU output differs");
 // Exact bytes, not just tolerant downstream GPU output; owner survives source writes.
 size_t checked_vertices=0;
 for(size_t i=0;i<draws.size();++i){auto &d=draws[i];batch.cpu_only=true;batch.direct=true;batch.submit(d,programs[i],memory.data());
  require(batch.vertices.size()==d.packets.size(),"unexpected fixture boundary");
  for(size_t v=0;v<d.packets.size();++v){float expected[12];reference_decode_split(memory.data(),d.packets[v].position,d.packets[v].color,expected);require(!std::memcmp(expected,batch.vertices[v].v,48),"exact decoded input mismatch");++checked_vertices;}
  auto owned=batch.vertices;auto p=d.packets.front();float old;std::memcpy(&old,memory.data()+p.position,4);float changed=old+13;std::memcpy(memory.data()+p.position,&changed,4);
  require(!std::memcmp(owned.data(),batch.vertices.data(),owned.size()*sizeof(IndexedPrograms::Vertex)),"borrowed guest mutation leaked");
  float decoded[12];reference_decode_split(memory.data(),p.position,p.color,decoded);require(std::memcmp(decoded,owned.front().v,48)!=0,"mutation negative not observable");
  std::memcpy(memory.data()+p.position,&old,4);batch.flush();
 }
 std::printf("qualification=pass exact_vertices=%zu output_floats=%zu owned_mutation=pass mutation_negative=detected\n",checked_vertices,reference.size());
 if(argc==4){timing_diagnostic(gpu,batch,draws,programs,memory,reference,points);return 0;}
 CpuPlacement placement;
 for(unsigned cpu=0;cpu<2;++cpu)for(unsigned pair=0;pair<4;++pair)for(unsigned order=0;order<2;++order){unsigned mode=order^(pair&1);pass(mode,cpu);batch.draws=batch.bytes=0;submission_ms=completion_ms=0;auto start=Clock::now();auto ticks=cpu_ticks();auto cy=cycles();unsigned repeats=cpu?400:20;
  for(unsigned i=0;i<repeats;++i)pass(mode,cpu);
  auto end=Clock::now();auto endticks=cpu_ticks();auto endcy=cycles();if(!cpu)require(!differences(reference,gpu.readback(points)),"timed output differs");
  std::printf("{\"cpu_only\":%u,\"pair\":%u,\"direct\":%u,\"passes\":%u,\"total_ms\":%.6f,\"thread_cpu_ms\":%.6f,\"cycles\":%llu,\"draws\":%llu,\"bytes\":%llu,\"submission_ms\":%.6f,\"completion_ms\":%.6f}\n",cpu,pair,mode,repeats,std::chrono::duration<double,std::milli>(end-start).count(),double(endticks-ticks)/10000,endcy-cy,batch.draws,batch.bytes,submission_ms,completion_ms);
 }
 std::puts("Feasibility only: missing actual reserve/commit ABI and pixel/resource/fence boundaries. No native FPS claim.");return 0;
}catch(const std::exception &e){std::fprintf(stderr,"ERROR: %s\n",e.what());return 1;}
