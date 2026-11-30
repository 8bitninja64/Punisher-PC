#include "alias_access.h"
#include <cstdio>
#include <cstring>
#include <thread>
#include <atomic>
#include <vector>
#include <chrono>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
static AliasAccess *active;
static LONG CALLBACK handler(EXCEPTION_POINTERS *e){return active?active->fault(*e->ExceptionRecord):EXCEPTION_CONTINUE_SEARCH;}
static int failures;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);++failures;}}while(0)
struct Service {
    HANDLE request=CreateEventW(nullptr,FALSE,FALSE,nullptr),done=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    std::atomic<bool> stop{false};std::atomic<DWORD> worker_id{0},caller_id{0};
    uint8_t *private_view;std::vector<uint8_t> completed;
    std::atomic<uint64_t> copies{0};std::atomic<bool> publish{false},fail_request{false};
    std::thread worker;
    Service(uint8_t *view,size_t bytes):private_view(view),completed(bytes),worker([this]{
        worker_id=GetCurrentThreadId();
        ComPtr<IDXGIFactory1> factory;ComPtr<IDXGIAdapter1> adapter;
        if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))TerminateProcess(GetCurrentProcess(),97);
        SIZE_T largest=0;
        for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> next;if(factory->EnumAdapters1(i,&next)==DXGI_ERROR_NOT_FOUND)break;
            DXGI_ADAPTER_DESC1 d{};next->GetDesc1(&d);
            if(!(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)&&(!adapter||d.DedicatedVideoMemory>largest)){adapter=next;largest=d.DedicatedVideoMemory;}}
        ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;D3D_FEATURE_LEVEL level;
        if(!adapter||FAILED(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,&level,&context)))TerminateProcess(GetCurrentProcess(),97);
        DXGI_ADAPTER_DESC1 description{};adapter->GetDesc1(&description);
        std::printf("GPU access probe adapter: %ls\n",description.Description);
        D3D11_TEXTURE2D_DESC desc{};desc.Width=128;desc.Height=128;desc.MipLevels=desc.ArraySize=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
        ComPtr<ID3D11Texture2D> gpu,staging;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,&gpu)))TerminateProcess(GetCurrentProcess(),97);
        desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,&staging)))TerminateProcess(GetCurrentProcess(),97);
        D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> fence;
        if(FAILED(device->CreateQuery(&qd,&fence)))TerminateProcess(GetCurrentProcess(),97);
        for(;;){if(WaitForSingleObject(request,5000)!=WAIT_OBJECT_0)TerminateProcess(GetCurrentProcess(),97);
            if(stop)return;
            if(publish) {
                context->UpdateSubresource(gpu.Get(),0,nullptr,completed.data(),512,0);
                context->End(fence.Get());context->Flush();BOOL ready=FALSE;HRESULT hr;
                auto start=GetTickCount64();
                while((hr=context->GetData(fence.Get(),&ready,sizeof ready,0))==S_FALSE){
                    if(GetTickCount64()-start>5000)TerminateProcess(GetCurrentProcess(),97);SwitchToThread();}
                if(FAILED(hr)||!ready)TerminateProcess(GetCurrentProcess(),97);
            } else {
                context->CopyResource(staging.Get(),gpu.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
                if(FAILED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)))TerminateProcess(GetCurrentProcess(),97);
                for(unsigned y=0;y<128;++y)std::memcpy(private_view+y*512,static_cast<uint8_t*>(mapped.pData)+y*mapped.RowPitch,512);
                context->Unmap(staging.Get(),0);++copies;
            }
            SetEvent(done);
        }
    }){}
    ~Service(){stop=true;SetEvent(request);worker.join();CloseHandle(request);CloseHandle(done);}
    static bool materialize(void *p) {
        auto &s=*static_cast<Service*>(p);s.caller_id=GetCurrentThreadId();
        if(s.fail_request)return false;
        if(s.caller_id==s.worker_id)return false; // never wait on ourselves
        s.publish=false;SetEvent(s.request);return WaitForSingleObject(s.done,5000)==WAIT_OBJECT_0;
    }
    void complete_gpu(){publish=true;SetEvent(request);if(WaitForSingleObject(done,5000)!=WAIT_OBJECT_0)TerminateProcess(GetCurrentProcess(),97);}
};
// A leaf SEH check verifies the VEH doesn't swallow unrelated exceptions.
static bool inaccessible(volatile uint8_t *p) {
    __try{(void)*p;return false;}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return true;}
}
int main() {
    constexpr size_t bytes=65536;
    HANDLE section=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(bytes),nullptr);
    if(!section)return 2;
    auto a=static_cast<uint8_t*>(MapViewOfFile(section,FILE_MAP_ALL_ACCESS,0,0,bytes));
    auto b=static_cast<uint8_t*>(MapViewOfFile(section,FILE_MAP_ALL_ACCESS,0,0,bytes));
    auto internal=static_cast<uint8_t*>(MapViewOfFile(section,FILE_MAP_ALL_ACCESS,0,0,bytes));
    if(!a||!b||!internal)return 2;
    {
        Service service(internal,bytes);AliasAccess tracker(a,b,bytes,Service::materialize,&service);
        active=&tracker;PVOID registration=AddVectoredExceptionHandler(1,handler);if(!registration)return 2;
        auto va=static_cast<volatile uint8_t*>(a),vb=static_cast<volatile uint8_t*>(b);
        std::memset(service.completed.data(),0xA5,bytes);service.complete_gpu();tracker.arm();
        CHECK(va[100]==0xA5);CHECK(vb[100]==0xA5);
        CHECK(tracker.stats().materializations==1&&!tracker.stats().written);
        vb[100]=0x31;CHECK(va[100]==0x31);CHECK(tracker.stats().written);
        CHECK(service.caller_id!=service.worker_id);
        std::memset(service.completed.data(),0xB6,bytes);service.complete_gpu();tracker.arm();
        va[4095]=0x42;CHECK(vb[4095]==0x42&&vb[4096]==0xB6); // write-first preserves neighbours
        CHECK(tracker.stats().materializations==1&&tracker.stats().written);
        // Different addresses on the same backing, simultaneous faulting consumers.
        for(unsigned epoch=0;epoch<32;++epoch) {
            std::memset(service.completed.data(),int(epoch),bytes);service.complete_gpu();tracker.arm();
            std::atomic<bool> go{false};std::atomic<unsigned> bad{0};std::vector<std::thread> readers;
            for(unsigned i=0;i<8;++i)readers.emplace_back([&,i]{
                while(!go.load())SwitchToThread();volatile uint8_t *view=i%2?va:vb;
                if(view[8192+i]!=epoch)++bad;view[8192+i]=uint8_t(0x80+i);
            });
            go=true;for(auto &t:readers)t.join();
            CHECK(!bad&&tracker.stats().materializations==1&&tracker.stats().written);
            for(unsigned i=0;i<8;++i)CHECK(internal[8192+i]==0x80+i);
        }
        // Synthetic GPU transfers, not gameplay: EVERY epoch waits for actual
        // GPU completion in both modes. Only CPU visibility/readback is deferred.
        for(unsigned rate:{0u,1u,10u,100u})for(bool lazy:{false,true}) {
            tracker.disarm();uint64_t begin_copies=service.copies.load();auto begin=std::chrono::steady_clock::now();
            for(unsigned epoch=0;epoch<200;++epoch) {
                std::memset(service.completed.data(),int(epoch&255),bytes);service.complete_gpu();
                if(lazy)tracker.arm();else CHECK(Service::materialize(&service));
                if(epoch%100<rate)CHECK(va[bytes-1]==(epoch&255));
            }
            double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            CHECK(service.copies-begin_copies==(lazy?2*rate:200));
            std::printf("mode=%s access_rate=%u%% epochs=200 readbacks=%llu wall_ms=%.3f (synthetic GPU transfer)\n",lazy?"deferred":"eager",rate,service.copies-begin_copies,ms);
        }
        EXCEPTION_RECORD other{};other.ExceptionCode=EXCEPTION_ACCESS_VIOLATION;other.NumberParameters=2;
        other.ExceptionInformation[0]=8;other.ExceptionInformation[1]=reinterpret_cast<ULONG_PTR>(a);
        CHECK(tracker.fault(other)==EXCEPTION_CONTINUE_SEARCH); // execution is not a data access
        other.ExceptionInformation[0]=0;other.ExceptionCode=EXCEPTION_GUARD_PAGE;
        CHECK(tracker.fault(other)==EXCEPTION_CONTINUE_SEARCH);
        // Failed materialization cannot expose old bytes or mark them current.
        std::memset(service.completed.data(),0xD7,bytes);service.complete_gpu();tracker.arm();
        service.fail_request=true;CHECK(inaccessible(va));CHECK(inaccessible(vb));
        CHECK(tracker.stats().materializations==0&&!tracker.stats().written);
        MEMORY_BASIC_INFORMATION info{};VirtualQuery(a,&info,sizeof info);CHECK(info.Protect==PAGE_NOACCESS);
        service.fail_request=false;CHECK(vb[0]==0xD7);
        // Deliberately create a missing alias to prove why catalog completeness
        // is a prerequisite, not something a two-view tracker can infer.
        auto omitted=static_cast<volatile uint8_t*>(MapViewOfFile(section,FILE_MAP_ALL_ACCESS,0,0,bytes));
        CHECK(omitted);
        if(omitted) {
            std::memset(service.completed.data(),0xE8,bytes);service.complete_gpu();tracker.arm();
            CHECK(omitted[0]==0xD7); // stale: it bypasses the access fault
            omitted[1]=0x19;CHECK(!tracker.stats().written&&tracker.stats().materializations==0);
            UnmapViewOfFile(const_cast<uint8_t*>(omitted));
            CHECK(va[0]==0xE8); // registered alias still requests the current version
            std::puts("missing-alias counterexample reproduced; incomplete catalogs cannot authorize deferral");
        }
        auto outside=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_NOACCESS));
        CHECK(outside&&inaccessible(outside));if(outside)VirtualFree(outside,0,MEM_RELEASE);
        tracker.disarm();RemoveVectoredExceptionHandler(registration);active=nullptr;
    }
    UnmapViewOfFile(internal);UnmapViewOfFile(b);UnmapViewOfFile(a);CloseHandle(section);
    std::printf("alias CPU-access checks: %d failures\n",failures);return failures?1:0;
}
