// Standalone D3D11 completion isolation. No guest memory or game state.
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <cstdio>
#include <cwchar>
#include <cstdlib>
using Microsoft::WRL::ComPtr;
static LARGE_INTEGER frequency;
static long long clock_ticks(){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart;}
static double ms(long long n){return double(n)*1000/frequency.QuadPart;}
static double cpu_ms(){FILETIME c,e,k,u;GetThreadTimes(GetCurrentThread(),&c,&e,&k,&u);ULARGE_INTEGER a{},b{};a.LowPart=k.dwLowDateTime;a.HighPart=k.dwHighDateTime;b.LowPart=u.dwLowDateTime;b.HighPart=u.dwHighDateTime;return double(a.QuadPart+b.QuadPart)/10000;}
static void check(HRESULT hr,const char* where){if(FAILED(hr)){std::fprintf(stderr,"%s HRESULT=%08X\n",where,unsigned(hr));std::exit(2);}}
int main(){
 QueryPerformanceFrequency(&frequency);ComPtr<IDXGIFactory1> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"factory");
 ComPtr<IDXGIAdapter1> adapter;SIZE_T largest=0;
 for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> a;if(factory->EnumAdapters1(i,&a)==DXGI_ERROR_NOT_FOUND)break;DXGI_ADAPTER_DESC1 d{};check(a->GetDesc1(&d),"adapter");if(!(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)&&(!adapter||d.DedicatedVideoMemory>largest)){adapter=a;largest=d.DedicatedVideoMemory;}}
 if(!adapter)return 3;DXGI_ADAPTER_DESC1 desc{};adapter->GetDesc1(&desc);std::fwprintf(stderr,L"adapter=%s\n",desc.Description);
 ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;D3D_FEATURE_LEVEL level;
 check(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,&level,&context),"device");
 ComPtr<ID3D11Query> event,disjoint,t0,t1;D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};check(device->CreateQuery(&q,&event),"event");
 q.Query=D3D11_QUERY_TIMESTAMP_DISJOINT;check(device->CreateQuery(&q,&disjoint),"disjoint");q.Query=D3D11_QUERY_TIMESTAMP;check(device->CreateQuery(&q,&t0),"t0");check(device->CreateQuery(&q,&t1),"t1");
 const auto start=clock_ticks();
 std::puts("order,timestamps,yield_mode,iteration,submit_ms,poll_ms,thread_cpu_ms,false_polls,pending_span_ms,ready_gap_ms,gpu_span_ms,disjoint");
 for(unsigned order=0;order<2;++order)for(unsigned v=0;v<6;++v){unsigned variant=order?5-v:v,stamp=variant/3,yield=variant%3;
  for(unsigned n=0;n<16;++n){
   if(ms(clock_ticks()-start)>25000){std::fputs("bounded run incomplete\n",stderr);return 97;}
   double cpu=cpu_ms();auto begin=clock_ticks();
   if(stamp){context->Begin(disjoint.Get());context->End(t0.Get());context->End(t1.Get());context->End(disjoint.Get());}
   context->End(event.Get());context->Flush();auto submitted=clock_ticks();BOOL ready=FALSE;HRESULT hr;unsigned polls=0;long long first=0,last=0;
   while((hr=context->GetData(event.Get(),&ready,sizeof ready,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE){
    last=clock_ticks();if(!first)first=last;++polls;
    if(ms(last-submitted)>2000){std::fputs("single-query timeout\n",stderr);return 98;}
    if(yield==0)SwitchToThread();else if(yield==1)Sleep(0);else YieldProcessor();
   }
   auto done=clock_ticks();check(hr,"event poll");if(hr!=S_OK||!ready)return 4;
   double cpu_delta=cpu_ms()-cpu,gpu=-1;D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d{};
   if(stamp){UINT64 a=0,b=0;hr=context->GetData(disjoint.Get(),&d,sizeof d,D3D11_ASYNC_GETDATA_DONOTFLUSH);check(hr,"disjoint read");if(hr!=S_OK)return 5;
    hr=context->GetData(t0.Get(),&a,sizeof a,D3D11_ASYNC_GETDATA_DONOTFLUSH);check(hr,"timestamp0 read");if(hr!=S_OK)return 6;
    hr=context->GetData(t1.Get(),&b,sizeof b,D3D11_ASYNC_GETDATA_DONOTFLUSH);check(hr,"timestamp1 read");if(hr!=S_OK)return 7;
    if(!d.Disjoint&&d.Frequency)gpu=double(b-a)*1000/d.Frequency;
   }
   std::printf("%u,%u,%u,%u,%.6f,%.6f,%.6f,%u,%.6f,%.6f,%.9f,%u\n",order,stamp,yield,n,ms(submitted-begin),ms(done-submitted),cpu_delta,polls,first?ms(last-first):0,last?ms(done-last):0,gpu,unsigned(d.Disjoint));
  }
 }
 std::fflush(stdout);std::fputs("complete=1 queries=192; offline probe, not game acceptance\n",stderr);return 0;
}
