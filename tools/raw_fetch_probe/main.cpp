// Isolated fixed-layout ownership/fetch experiment. No production registration.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <vector>
#include <array>
#include <chrono>
#include <stdexcept>
#include <string>
#include <cstdio>
#include <cstring>
#include <algorithm>
using Microsoft::WRL::ComPtr;
using Clock=std::chrono::steady_clock;
extern "C" int decode(const void*,unsigned,float*);
static void check(HRESULT hr){if(FAILED(hr))throw std::runtime_error("D3D failure "+std::to_string(unsigned(hr)));}
static const char *shader=R"(
struct O {float4 p:SV_POSITION;float4 c:COLOR;float2 uv:TEXCOORD;};
struct I {float4 p:POSITION;float4 c:COLOR;float4 uv:TEXCOORD;};
O expanded(I i){O o;o.p=i.p;o.c=i.c;o.uv=i.uv.xy;return o;}
ByteAddressBuffer data:register(t0);
O raw(uint id:SV_VertexID){uint a=id*24;O o;o.p=float4(asfloat(data.Load3(a)),1);
uint c=data.Load(a+12);o.c=float4((c>>16)&255,(c>>8)&255,c&255,c>>24)/255.0;
o.uv=asfloat(data.Load2(a+16));return o;}
float4 pixel(O i):SV_TARGET {return float4(i.c.rgb*0.5+float3(i.uv,0)*0.5,i.c.a);}
)";
struct Probe {
 ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
 ComPtr<ID3D11VertexShader> vs[2];ComPtr<ID3D11PixelShader> ps;ComPtr<ID3D11InputLayout> layout;
 ComPtr<ID3D11Buffer> vb,raw;ComPtr<ID3D11ShaderResourceView> srv;
 ComPtr<ID3D11Texture2D> target,staging;ComPtr<ID3D11RenderTargetView> rtv;
 ComPtr<ID3D11Query> completion;std::vector<uint8_t> owned;std::vector<float> expanded;
 Probe(){
  ComPtr<IDXGIFactory1> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
  ComPtr<IDXGIAdapter1> chosen;SIZE_T best=0;
  for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> a;if(factory->EnumAdapters1(i,&a)==DXGI_ERROR_NOT_FOUND)break;
   DXGI_ADAPTER_DESC1 desc;check(a->GetDesc1(&desc));if(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
   if(!chosen||desc.DedicatedVideoMemory>best){chosen=a;best=desc.DedicatedVideoMemory;}}
  if(!chosen)throw std::runtime_error("No hardware adapter");DXGI_ADAPTER_DESC1 desc;check(chosen->GetDesc1(&desc));
  std::printf("adapter vendor=%u device=%u\n",desc.VendorId,desc.DeviceId);
  check(D3D11CreateDevice(chosen.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,nullptr,&c));
  auto compile=[&](const char *entry,const char *profile){ComPtr<ID3DBlob> code,error;
   HRESULT h=D3DCompile(shader,std::strlen(shader),"raw_fetch",nullptr,nullptr,entry,profile,
      D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_IEEE_STRICTNESS,0,&code,&error);
   if(error)std::fwrite(error->GetBufferPointer(),1,error->GetBufferSize(),stderr);check(h);return code;};
  for(unsigned mode=0;mode<2;++mode){auto code=compile(mode?"raw":"expanded","vs_5_0");check(d->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&vs[mode]));
   if(!mode){D3D11_INPUT_ELEMENT_DESC attrs[]={{"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},{"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16,D3D11_INPUT_PER_VERTEX_DATA,0},{"TEXCOORD",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,32,D3D11_INPUT_PER_VERTEX_DATA,0}};
    check(d->CreateInputLayout(attrs,3,code->GetBufferPointer(),code->GetBufferSize(),&layout));}}
  auto code=compile("pixel","ps_5_0");check(d->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&ps));
  D3D11_BUFFER_DESC b{};b.ByteWidth=4096*48;b.BindFlags=D3D11_BIND_VERTEX_BUFFER;b.Usage=D3D11_USAGE_DYNAMIC;b.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;check(d->CreateBuffer(&b,nullptr,&vb));
  b.ByteWidth=4096*24;b.BindFlags=D3D11_BIND_SHADER_RESOURCE;b.Usage=D3D11_USAGE_DEFAULT;b.CPUAccessFlags=0;b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;check(d->CreateBuffer(&b,nullptr,&raw));
  D3D11_SHADER_RESOURCE_VIEW_DESC view{};view.Format=DXGI_FORMAT_R32_TYPELESS;view.ViewDimension=D3D11_SRV_DIMENSION_BUFFEREX;view.BufferEx.NumElements=b.ByteWidth/4;view.BufferEx.Flags=D3D11_BUFFEREX_SRV_FLAG_RAW;check(d->CreateShaderResourceView(raw.Get(),&view,&srv));
  D3D11_TEXTURE2D_DESC t{};t.Width=t.Height=64;t.MipLevels=t.ArraySize=1;t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.SampleDesc.Count=1;t.BindFlags=D3D11_BIND_RENDER_TARGET;check(d->CreateTexture2D(&t,nullptr,&target));check(d->CreateRenderTargetView(target.Get(),nullptr,&rtv));
  t.BindFlags=0;t.Usage=D3D11_USAGE_STAGING;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;check(d->CreateTexture2D(&t,nullptr,&staging));
  D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};check(d->CreateQuery(&q,&completion));
  D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;ComPtr<ID3D11RasterizerState> rs;check(d->CreateRasterizerState(&raster,&rs));c->RSSetState(rs.Get());
  D3D11_VIEWPORT viewport{0,0,64,64,0,1};c->RSSetViewports(1,&viewport);c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->PSSetShader(ps.Get(),nullptr,0);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
 }
 void clear(){float value[4]={0.0625f,0.125f,0.25f,1};c->ClearRenderTargetView(rtv.Get(),value);}
 void submit(std::vector<uint8_t>& guest,unsigned n,bool candidate,bool mutate=false,bool broken=false){
  if(!n||n>4096||n%3||guest.size()!=16+size_t(n)*24)throw std::runtime_error("invalid bounded layout");
  // No cached guest pointer survives the callback. Baseline owns decoded records;
  // candidate owns original bytes. Both pay their real CPU copy/conversion cost.
  if(candidate)owned.assign(guest.begin()+16,guest.end());
  else {expanded.resize(size_t(n)*12);if(!decode(guest.data(),n,expanded.data()))throw std::runtime_error("decoder rejected");}
  if(mutate)std::fill(guest.begin()+16,guest.end(),0); // borrowed storage revoked before upload
  if(candidate&&broken)owned.assign(guest.begin()+16,guest.end());
  ID3D11ShaderResourceView *none=nullptr;c->VSSetShaderResources(0,1,&none);
  if(candidate){D3D11_BOX box{0,0,0,n*24,1,1};c->UpdateSubresource(raw.Get(),0,&box,owned.data(),0,0);c->VSSetShaderResources(0,1,srv.GetAddressOf());c->IASetInputLayout(nullptr);
   ID3D11Buffer *nullBuffer=nullptr;UINT z=0;c->IASetVertexBuffers(0,1,&nullBuffer,&z,&z);}
  else {D3D11_MAPPED_SUBRESOURCE map{};check(c->Map(vb.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map));std::memcpy(map.pData,expanded.data(),size_t(n)*48);c->Unmap(vb.Get(),0);UINT stride=48,offset=0;c->IASetVertexBuffers(0,1,vb.GetAddressOf(),&stride,&offset);c->IASetInputLayout(layout.Get());}
  c->VSSetShader(vs[candidate].Get(),nullptr,0);c->Draw(n,0);
 }
 void finish(){c->End(completion.Get());c->Flush();BOOL done=FALSE;auto deadline=Clock::now()+std::chrono::seconds(5);HRESULT hr;
  while((hr=c->GetData(completion.Get(),&done,sizeof done,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE){if(Clock::now()>deadline)throw std::runtime_error("completion timeout");SwitchToThread();}check(hr);if(!done)throw std::runtime_error("incomplete event");}
 std::vector<uint8_t> pixels(){c->CopyResource(staging.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE m{};check(c->Map(staging.Get(),0,D3D11_MAP_READ,0,&m));std::vector<uint8_t> result(16384);for(unsigned y=0;y<64;++y)std::memcpy(result.data()+y*256,(uint8_t*)m.pData+y*m.RowPitch,256);c->Unmap(staging.Get(),0);return result;}
};
static std::vector<uint8_t> input(unsigned count,unsigned variant){
 std::vector<uint8_t> data(16+count*24);float positions[3][3]={{-.8f,-.8f,.5f},{0,.8f,.5f},{.8f,-.8f,.5f}};
 for(unsigned i=0;i<count;++i){uint8_t *v=data.data()+16+i*24;std::memcpy(v,positions[i%3],12);
  uint32_t color=0xff000000u|((variant*7919+i%3*0x213547)&0xffffff);std::memcpy(v+12,&color,4);float uv[2]={float((i+variant)%17)/16,float((i+variant*3)%19)/18};std::memcpy(v+16,uv,8);}
 return data;
}
static unsigned diff(const std::vector<uint8_t>&a,const std::vector<uint8_t>&b){unsigned bad=0;for(size_t i=0;i<a.size();++i)bad+=std::abs(int(a[i])-int(b[i]))>1;return bad;}
int main()try{
 Probe p;p.clear();p.finish();auto background=p.pixels();unsigned cases=0;bool negative=false;
 for(unsigned n:{3u,6u,24u,384u})for(unsigned variant=0;variant<16;++variant){std::vector<uint8_t> images[2];
  for(unsigned mode=0;mode<2;++mode){auto guest=input(n,variant);p.clear();p.submit(guest,n,mode,true);p.finish();images[mode]=p.pixels();}
  if(diff(background,images[0])<100)throw std::runtime_error("invisible qualification");
  if(diff(images[0],images[1]))throw std::runtime_error("CPU/raw pixel mismatch");++cases;
  if(!negative){auto guest=input(n,variant);p.clear();p.submit(guest,n,true,true,true);p.finish();negative=diff(images[0],p.pixels())>0;}}
 // Two disjoint draws mutate the same source and GPU upload resource before
 // completion. Compare all pixels, including the first draw's retained data.
 std::vector<uint8_t> queued[2];
 for(unsigned mode=0;mode<2;++mode){p.clear();
  for(unsigned side=0;side<2;++side){auto guest=input(3,side*13+1);
   for(unsigned v=0;v<3;++v){float x;std::memcpy(&x,guest.data()+16+v*24,4);x=x*.45f+(side?.5f:-.5f);std::memcpy(guest.data()+16+v*24,&x,4);}
   p.submit(guest,3,mode,true);
  }p.finish();queued[mode]=p.pixels();
 }
 if(diff(queued[0],queued[1]))throw std::runtime_error("queued mutation mismatch");
 std::puts("queued_resource_mutation=pass visible_output=pass");
 if(!negative)throw std::runtime_error("stale ownership control escaped");
 unsigned rejected=0;for(unsigned n:{0u,4u,4098u}){auto guest=input(n,0);try{p.submit(guest,n,true);}catch(const std::runtime_error&){++rejected;}}
 if(rejected!=3)throw std::runtime_error("bounds control escaped");
 std::printf("qualification pairs=%u borrowed_mutation=pass stale_negative=detected bounds=%u tolerance=1_UNORM_byte\n",cases,rejected);
 for(unsigned n:{6u,24u,384u})for(unsigned round=0;round<4;++round)for(unsigned order=0;order<2;++order){unsigned mode=(order+round)%2;auto guest=input(n,round+1);
  p.clear();for(unsigned warm=0;warm<8;++warm)p.submit(guest,n,mode);p.finish();
  constexpr unsigned repeats=512;auto begin=Clock::now();for(unsigned i=0;i<repeats;++i)p.submit(guest,n,mode);auto submitted=Clock::now();p.finish();auto end=Clock::now();
  auto actual=p.pixels();p.clear();p.submit(guest,n,false);p.finish();if(diff(actual,p.pixels()))throw std::runtime_error("timed output mismatch");
  std::printf("{\"vertices\":%u,\"round\":%u,\"raw\":%u,\"draws\":%u,\"submit_ms\":%.6f,\"total_ms\":%.6f,\"bytes_per_draw\":%u}\n",n,round,mode,repeats,std::chrono::duration<double,std::milli>(submitted-begin).count(),std::chrono::duration<double,std::milli>(end-begin).count(),n*(mode?24:48));}
 std::puts("Synthetic fixed-layout GPU draws. Total includes ownership, CPU reference decode, upload, draw and actual completion. No game gain claim.");return 0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
