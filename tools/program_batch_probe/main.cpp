#include "gpu_base.h"
#include <regex>
struct IndexedPrograms {
 struct Vertex {float v[12];uint32_t state;};
 static_assert(sizeof(Vertex)==52);
 Gpu &gpu;ComPtr<ID3D11Buffer> constants;ComPtr<ID3D11InputLayout> layout;
 std::map<std::vector<uint32_t>,ComPtr<ID3D11VertexShader>> shaders;
 std::vector<Vertex> vertices;std::vector<uint32_t> indices;std::vector<float> states;
 const std::vector<uint32_t> *active=nullptr;unsigned limit;bool broken=false;uint64_t draws=0,bytes=0;
 IndexedPrograms(Gpu &g,const std::vector<CapturedProgram>&programs,unsigned n):gpu(g),limit(n){
  require(n&&n<=16,"state limit");D3D11_BUFFER_DESC d{};d.ByteWidth=16*3072;d.Usage=D3D11_USAGE_DYNAMIC;d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;checked(gpu.device->CreateBuffer(&d,nullptr,&constants));
  for(auto &p:programs){if(shaders.count(p.words))continue;std::string s=resident_vertex_source(p.words.data(),UINT(p.words.size()/4),7);
   auto replace=[&](const std::string &from,const std::string &to){auto at=s.find(from);require(at!=std::string::npos&&s.find(from,at+from.size())==std::string::npos,"shader anchor ambiguous");s.replace(at,from.size(),to);};
   replace("float4 c[192];","float4 indexedConstants[3072];");
   s=std::regex_replace(s,std::regex("\\bc\\["),"indexedConstants[stateBase+");
   replace("struct VIn {","struct VIn { uint state : ATTR3;");
   replace("ResidentVertex main(VIn i) {","ResidentVertex main(VIn i) { uint stateBase=i.state*192;");
   auto code=compile(s,"vs_5_0");ComPtr<ID3D11VertexShader> shader;checked(gpu.device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader));shaders.emplace(p.words,std::move(shader));
   if(!layout){D3D11_INPUT_ELEMENT_DESC a[4];for(UINT i=0;i<3;++i)a[i]={"ATTR",i,DXGI_FORMAT_R32G32B32A32_FLOAT,0,i*16,D3D11_INPUT_PER_VERTEX_DATA,0};a[3]={"ATTR",3,DXGI_FORMAT_R32_UINT,0,48,D3D11_INPUT_PER_VERTEX_DATA,0};checked(gpu.device->CreateInputLayout(a,4,code->GetBufferPointer(),code->GetBufferSize(),&layout));}
  }
 }
 void flush(){if(vertices.empty())return;require(active&&!states.empty(),"empty state ownership");
  gpu.upload(gpu.vertices.Get(),vertices.data(),vertices.size()*sizeof(Vertex));gpu.upload(gpu.indices.Get(),indices.data(),indices.size()*4);gpu.upload(constants.Get(),states.data(),states.size()*4);
  UINT stride=sizeof(Vertex),offset=0;gpu.context->IASetInputLayout(layout.Get());gpu.context->IASetVertexBuffers(0,1,gpu.vertices.GetAddressOf(),&stride,&offset);gpu.context->VSSetConstantBuffers(1,1,constants.GetAddressOf());gpu.context->VSSetShader(shaders.at(*active).Get(),nullptr,0);gpu.context->DrawIndexed(UINT(indices.size()),0,0);
  ++draws;bytes+=vertices.size()*sizeof(Vertex)+indices.size()*4+states.size()*4;vertices.clear();indices.clear();states.clear();active=nullptr;
 }
 void submit(const Draw &d,const CapturedProgram &p,const uint8_t *memory){
  if(active&&(*active!=p.words||states.size()/768>=limit||(vertices.size()+d.packets.size())*sizeof(Vertex)>(1u<<20)||indices.size()+d.indices.size()>65536))flush();
  require(d.packets.size()*sizeof(Vertex)<=(1u<<20)&&d.indices.size()<=65536,"individual draw capacity");active=&p.words;
  UINT base=UINT(vertices.size()),state=broken?0:UINT(states.size()/768);states.insert(states.end(),p.constants.begin(),p.constants.end());
  for(auto &packet:d.packets){Vertex v;reference_decode_split(memory,packet.position,packet.color,v.v);v.state=state;vertices.push_back(v);}
  for(auto i:d.indices){require(i<d.packets.size(),"index range");indices.push_back(base+i);}
 }
};
int main(int argc,char **argv)try{
 require(argc==3,"usage: program_batch_probe workload.bin programs.bin");require(std::getenv("PUNISHER_GPU_SMALL_VERTEX_BUFFER")&&std::string(std::getenv("PUNISHER_GPU_SMALL_VERTEX_BUFFER"))=="1","qualified1MiB reference required");
 auto draws=load(argv[1]);auto memory=reconstruct(draws);auto programs=load_programs(argv[2],draws);size_t points=0;for(auto &d:draws)points+=d.indices.size();Gpu gpu(points,programs);OwnedInputAtlas unused(1u<<18,1u<<18);Sink sink;
 auto pass=[&](IndexedPrograms *batch){gpu.begin();gpu.context->VSSetConstantBuffers(1,1,gpu.constants.GetAddressOf());for(size_t i=0;i<draws.size();++i){if(batch)batch->submit(draws[i],programs[i],memory.data());else gpu.submit(draws[i],programs[i],memory.data(),unused,sink,false);}if(batch)batch->flush();gpu.finish();};
 pass(nullptr);auto reference=gpu.readback(points);
 for(unsigned limit:{4u,16u}){
  IndexedPrograms batch(gpu,programs,limit);pass(&batch);require(!differences(reference,gpu.readback(points)),"indexed constants output differs");
  // Borrowed constants must not change already prepared vertices before flush.
  auto original=programs[0].constants;gpu.begin();batch.submit(draws[0],programs[0],memory.data());programs[0].constants.fill(0);batch.flush();programs[0].constants=original;gpu.finish();auto actual=gpu.readback(draws[0].indices.size());std::vector<float> first(reference.begin(),reference.begin()+actual.size());require(!differences(first,actual),"borrowed constants leaked");
  batch.broken=true;pass(&batch);require(differences(reference,gpu.readback(points))>0,"wrong state negative escaped");batch.broken=false;
  std::printf("qualification=pass limit=%u output_floats=%zu borrowed_constants=pass wrong_state=detected\n",limit,reference.size());
  CpuPlacement placement;
  for(unsigned pair=0;pair<4;++pair)for(unsigned order=0;order<2;++order){unsigned mode=order^(pair&1);pass(mode?&batch:nullptr);batch.draws=batch.bytes=0;auto start=Clock::now();auto cpu=cpu_ticks();constexpr unsigned repeats=4;for(unsigned i=0;i<repeats;++i)pass(mode?&batch:nullptr);auto end=Clock::now();auto endcpu=cpu_ticks();require(!differences(reference,gpu.readback(points)),"timed output differs");
   std::printf("{\"limit\":%u,\"pair\":%u,\"candidate\":%u,\"passes\":%u,\"total_ms\":%.6f,\"thread_cpu_ms\":%.6f,\"candidate_draws\":%llu,\"candidate_upload_bytes\":%llu}\n",limit,pair,mode,repeats,std::chrono::duration<double,std::milli>(end-start).count(),double(endcpu-cpu)/10000,batch.draws,batch.bytes);
  }
 }
 std::puts("Synthetic adjacency only; excludes real pixel/resource/completion boundaries. No native FPS claim.");return 0;
}catch(const std::exception&e){std::fprintf(stderr,"ERROR: %s\n",e.what());return 1;}
