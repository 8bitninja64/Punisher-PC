// Project-authored, offline exact ordinary-vertex transport experiment.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
using Microsoft::WRL::ComPtr;
using Vertex=std::array<uint32_t,32>;
using Clock=std::chrono::steady_clock;
static void check(HRESULT hr) {if(FAILED(hr))throw std::runtime_error("D3D failure "+std::to_string(uint32_t(hr)));}
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Packed {
 std::vector<Vertex> vertices;
 std::vector<uint32_t> indices,slots;
 void build(const std::vector<Vertex>& input) {
  size_t size=1;while(size<input.size()*2)size*=2;
  slots.assign(size,UINT32_MAX);vertices.clear();indices.clear();
  vertices.reserve(input.size());indices.reserve(input.size());
  for(const auto& v:input) {
   // Position hashes are lookup hints only. All 128 bytes decide equality.
   uint64_t h=0x9e3779b97f4a7c15ull;
   for(unsigned i=0;i<4;++i)h=(h^v[i])*0x100000001b3ull;
   h^=h>>32;size_t at=size_t(h)&(size-1);
   while(slots[at]!=UINT32_MAX && std::memcmp(vertices[slots[at]].data(),v.data(),128))at=(at+1)&(size-1);
   if(slots[at]==UINT32_MAX){slots[at]=uint32_t(vertices.size());vertices.push_back(v);}
   indices.push_back(slots[at]);
  }
 }
 void verify(const std::vector<Vertex>& source)const {
  require(indices.size()==source.size(),"index count");
  for(size_t i=0;i<source.size();++i)require(indices[i]<vertices.size() &&
   !std::memcmp(source[i].data(),vertices[indices[i]].data(),128),"expanded bytes differ");
 }
};
struct GPU {
 ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
 ComPtr<ID3D11Buffer> vb,ib,output,staging;
 ComPtr<ID3D11Query> completion;
 GPU() {
  ComPtr<IDXGIFactory1> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
  ComPtr<IDXGIAdapter1> chosen;
  for(UINT i=0;;++i){ComPtr<IDXGIAdapter1>a;if(factory->EnumAdapters1(i,&a)==DXGI_ERROR_NOT_FOUND)break;
   DXGI_ADAPTER_DESC1 d{};check(a->GetDesc1(&d));if(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
   if(!chosen)chosen=a;if(d.VendorId==0x10de){chosen=a;break;}}
  require(bool(chosen),"no hardware adapter");DXGI_ADAPTER_DESC1 desc{};check(chosen->GetDesc1(&desc));
  std::printf("adapter_vendor=%u adapter_device=%u\n",desc.VendorId,desc.DeviceId);
  D3D_FEATURE_LEVEL level;check(D3D11CreateDevice(chosen.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,&level,&context));
  const char* shader="struct V{uint4 a:TEXCOORD0;uint4 b:TEXCOORD1;uint4 c:TEXCOORD2;uint4 d:TEXCOORD3;uint4 e:TEXCOORD4;uint4 f:TEXCOORD5;uint4 g:TEXCOORD6;uint4 h:TEXCOORD7;};V main(V v){return v;}";
  ComPtr<ID3DBlob> code,error;check(D3DCompile(shader,std::strlen(shader),"identity",nullptr,nullptr,"main","vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&error));
  ComPtr<ID3D11VertexShader> vs;check(device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&vs));
  D3D11_INPUT_ELEMENT_DESC attrs[8]{};D3D11_SO_DECLARATION_ENTRY so[8]{};
  for(UINT i=0;i<8;++i){attrs[i]={"TEXCOORD",i,DXGI_FORMAT_R32G32B32A32_UINT,0,i*16,D3D11_INPUT_PER_VERTEX_DATA,0};so[i]={0,"TEXCOORD",i,0,4,0};}
  ComPtr<ID3D11InputLayout> layout;check(device->CreateInputLayout(attrs,8,code->GetBufferPointer(),code->GetBufferSize(),&layout));
  UINT stride=128;ComPtr<ID3D11GeometryShader> gs;
  check(device->CreateGeometryShaderWithStreamOutput(code->GetBufferPointer(),code->GetBufferSize(),so,8,&stride,1,D3D11_SO_NO_RASTERIZED_STREAM,nullptr,&gs));
  context->VSSetShader(vs.Get(),nullptr,0);context->GSSetShader(gs.Get(),nullptr,0);context->IASetInputLayout(layout.Get());
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  D3D11_BUFFER_DESC b{};b.ByteWidth=65536*128;b.Usage=D3D11_USAGE_DYNAMIC;b.BindFlags=D3D11_BIND_VERTEX_BUFFER;b.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
  check(device->CreateBuffer(&b,nullptr,&vb));b.ByteWidth=65536*4;b.BindFlags=D3D11_BIND_INDEX_BUFFER;check(device->CreateBuffer(&b,nullptr,&ib));
  b.ByteWidth=65536*128;b.Usage=D3D11_USAGE_DEFAULT;b.BindFlags=D3D11_BIND_STREAM_OUTPUT;b.CPUAccessFlags=0;check(device->CreateBuffer(&b,nullptr,&output));
  b.Usage=D3D11_USAGE_STAGING;b.BindFlags=0;b.CPUAccessFlags=D3D11_CPU_ACCESS_READ;check(device->CreateBuffer(&b,nullptr,&staging));
  D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};check(device->CreateQuery(&q,&completion));
 }
 void upload(ID3D11Buffer* buffer,const void* data,size_t bytes) {
  D3D11_MAPPED_SUBRESOURCE map{};check(context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&map));
  std::memcpy(map.pData,data,bytes);context->Unmap(buffer,0);
 }
 void draw(const std::vector<Vertex>& source,Packed& packed,bool indexed) {
  if(indexed)packed.build(source);
  const auto& vertices=indexed?packed.vertices:source;
  upload(vb.Get(),vertices.data(),vertices.size()*128);
  UINT stride=128,offset=0;ID3D11Buffer* v=vb.Get();context->IASetVertexBuffers(0,1,&v,&stride,&offset);
  ID3D11Buffer* out=output.Get();context->SOSetTargets(1,&out,&offset);
  if(indexed){upload(ib.Get(),packed.indices.data(),packed.indices.size()*4);context->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R32_UINT,0);context->DrawIndexed(UINT(source.size()),0,0);}
  else context->Draw(UINT(source.size()),0);
  context->SOSetTargets(0,nullptr,nullptr);
 }
 void finish() {
  context->End(completion.Get());context->Flush();BOOL ready=FALSE;HRESULT result;auto start=Clock::now();
  while((result=context->GetData(completion.Get(),&ready,sizeof ready,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE){
   require(Clock::now()-start<std::chrono::seconds(10),"completion timeout");SwitchToThread();}
  check(result);require(ready!=FALSE,"completion false");
 }
 void verify(const std::vector<Vertex>& source) {
  context->CopyResource(staging.Get(),output.Get());D3D11_MAPPED_SUBRESOURCE map{};
  check(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map));
  bool same=!std::memcmp(map.pData,source.data(),source.size()*128);context->Unmap(staging.Get(),0);require(same,"GPU expanded stream differs");
 }
};
static double cpu_ms(){FILETIME c,e,k,u;require(GetThreadTimes(GetCurrentThread(),&c,&e,&k,&u)!=FALSE,"thread times");
 ULARGE_INTEGER a{},b{};a.LowPart=k.dwLowDateTime;a.HighPart=k.dwHighDateTime;b.LowPart=u.dwLowDateTime;b.HighPart=u.dwHighDateTime;return double(a.QuadPart+b.QuadPart)/10000.;}
int main(int argc,char**argv)try {
 require(argc==2,"usage: ordinary_index_probe PRIVATE_VERTEX_DIRECTORY");
 std::vector<std::filesystem::path>paths;for(auto& e:std::filesystem::directory_iterator(argv[1]))if(e.path().extension()==".bin")paths.push_back(e.path());std::sort(paths.begin(),paths.end());
 require(paths.size()==12,"expected twelve captures");std::vector<std::vector<Vertex>> draws;
 for(auto& path:paths){auto bytes=std::filesystem::file_size(path);require(bytes && bytes%384==0 && bytes<=65536*128,"input size");
  std::vector<Vertex> v(size_t(bytes)/128);std::ifstream f(path,std::ios::binary);f.read(reinterpret_cast<char*>(v.data()),bytes);require(bool(f),"input read");draws.push_back(std::move(v));}
 Packed packed;size_t total=0,unique=0;
 for(auto& d:draws){packed.build(d);packed.verify(d);total+=d.size();unique+=packed.vertices.size();}
 // Identical positions with differing attributes must never merge; signed zero
 // and NaN payloads are bytes here, not floating-point equality shortcuts.
 std::vector<Vertex> control(6);for(unsigned i=0;i<6;++i)control[i][7]=i;
 control[0][8]=0x80000000;control[1][8]=0x7fc01234;packed.build(control);packed.verify(control);require(packed.vertices.size()==6,"collision merging");
 control[0][7]^=1;packed.build(control);packed.verify(control);
 std::printf("cpu_exact vertices=%zu unique=%zu\n",total,unique);
 GPU gpu;
 for(auto& d:draws)for(bool indexed:{false,true}){gpu.draw(d,packed,indexed);gpu.finish();gpu.verify(d);}
 for(bool indexed:{false,true}){gpu.draw(control,packed,indexed);gpu.finish();gpu.verify(control);}
 std::puts("gpu_exact=pass collision_and_mutation=pass");
 // Warm both paths before alternating orders; retain startup separately from
 // steady submission costs. GetThreadTimes is coarse, so use longer blocks.
 for(unsigned warm=0;warm<16;++warm){for(auto& d:draws)gpu.draw(d,packed,(warm&1)!=0);gpu.finish();}
 const unsigned repeats=256;
 for(unsigned order=0;order<8;++order){bool indexed=(order%4==1 || order%4==2);auto start=Clock::now();double cpu=cpu_ms();
  for(unsigned repeat=0;repeat<repeats;++repeat){for(auto& d:draws)gpu.draw(d,packed,indexed);gpu.finish();}
  double wall=std::chrono::duration<double,std::milli>(Clock::now()-start).count();cpu=cpu_ms()-cpu;
  std::printf("timing order=%u indexed=%u sequences=%u completed_wall_ms=%.6f thread_cpu_ms=%.6f\n",order,unsigned(indexed),repeats,wall,cpu);std::fflush(stdout);
 }
 return 0;
}catch(const std::exception& e){std::fprintf(stderr,"FAILED: %s\n",e.what());return 1;}
