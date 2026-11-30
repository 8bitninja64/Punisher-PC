#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>
#include <string>
#include <cstdio>

// One opt-in frame, bounded storage, and one non-flushing query attempt per
// later boundary. Never Flush, sleep, spin or replace a guest completion fence.
// Draw intervals exclude intervening CPU submission gaps; neither interval nor
// envelope is a GPU utilization measurement (preemption may affect both).
class GpuTimestamps {
    using Query = Microsoft::WRL::ComPtr<ID3D11Query>;
    struct Row { Query start,end; UINT64 a=0,b=0; LARGE_INTEGER cpu{};
        double cpu_ms=0; unsigned kind=0,count=0; bool ready=false; unsigned info[4]{}; };
    ID3D11DeviceContext *context=nullptr;
    Query disjoint;
    std::vector<Row> rows;
    std::string output,trigger;
    LARGE_INTEGER frequency{};
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
    unsigned used=0,skipped=0,polls=0;
    bool clock_ready=false,open=false;
    enum State { Disabled,Armed,Recording,Pending,Done } state=Disabled;
    bool write(const char *status) {
        FILE *f=std::fopen(output.c_str(),"wx");if(!f)return false;
        bool ok=std::fprintf(f,"# status=%s count=%u skipped=%u polls=%u frequency=%llu disjoint=%u\n",
            status,used,skipped,polls,clock.Frequency,unsigned(clock.Disjoint))>0;
        ok=std::fputs("draw,kind,count,cpu_call_ms,gpu_start,gpu_end,gpu_ms,ready,info0,info1,info2,info3\n",f)>=0&&ok;
        for(unsigned i=0;i<used;++i){const auto &r=rows[i];
            double ms=r.ready&&valid(clock,r.a,r.b)?double(r.b-r.a)*1000.0/clock.Frequency:-1;
            ok=std::fprintf(f,"%u,%u,%u,%.9f,%llu,%llu,%.9f,%u,%u,%u,%u,%u\n",i,r.kind,r.count,r.cpu_ms,r.a,r.b,ms,unsigned(r.ready),r.info[0],r.info[1],r.info[2],r.info[3])>0&&ok;
        }
        if(std::fclose(f))ok=false;
        state=Done;return ok;
    }
public:
    static bool valid(D3D11_QUERY_DATA_TIMESTAMP_DISJOINT c,UINT64 a,UINT64 b){
        return !c.Disjoint&&c.Frequency&&b>=a;
    }
    bool init(ID3D11Device *device,ID3D11DeviceContext *ctx,const char *path,const char *signal,unsigned capacity=1024){
        if(!path&&!signal)return true;
        if(!device||!ctx||!path||!*path||!signal||!*signal||!capacity||capacity>4096||state!=Disabled)return false;
        if(GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES)return false;
        if(!QueryPerformanceFrequency(&frequency)||frequency.QuadPart<=0)return false;
        context=ctx;output=path;trigger=signal;
        D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
        if(FAILED(device->CreateQuery(&q,&disjoint)))return false;
        q.Query=D3D11_QUERY_TIMESTAMP;rows.resize(capacity);
        for(auto &r:rows)if(FAILED(device->CreateQuery(&q,&r.start))||FAILED(device->CreateQuery(&q,&r.end)))return false;
        state=Armed;return true;
    }
    bool begin(unsigned kind,unsigned count){
        if(state!=Recording)return true;
        if(open)return false;
        if(used==rows.size()){++skipped;return true;}
        auto &r=rows[used];r.kind=kind;r.count=count;
        context->End(r.start.Get());QueryPerformanceCounter(&r.cpu);open=true;return true;
    }
    bool end(){
        if(state!=Recording)return true;
        if(!open)return used==rows.size();
        auto &r=rows[used];LARGE_INTEGER now;QueryPerformanceCounter(&now);
        r.cpu_ms=double(now.QuadPart-r.cpu.QuadPart)*1000.0/frequency.QuadPart;
        context->End(r.end.Get());++used;open=false;return true;
    }
    // Diagnostic labels for the row just closed by end().
    void note(unsigned a,unsigned b,unsigned c,unsigned d){
        if(state!=Recording||!used||open)return;auto &r=rows[used-1];r.info[0]=a;r.info[1]=b;r.info[2]=c;r.info[3]=d;
    }
    bool boundary(){
        if(state==Disabled||state==Done)return true;
        if(state==Armed){
            if(GetFileAttributesA(trigger.c_str())!=INVALID_FILE_ATTRIBUTES){context->Begin(disjoint.Get());state=Recording;}
            return true;
        }
        if(state==Recording){if(open)return false;context->End(disjoint.Get());state=Pending;return true;}
        ++polls;
        if(!clock_ready){
            HRESULT hr=context->GetData(disjoint.Get(),&clock,sizeof clock,D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if(FAILED(hr)|| (hr!=S_OK&&hr!=S_FALSE))return false;
            clock_ready=hr==S_OK;
        }
        if(clock_ready&&(!clock.Frequency||clock.Disjoint))return write("invalid_clock");
        bool all=clock_ready;
        for(unsigned i=0;i<used&&clock_ready;++i){auto &r=rows[i];if(r.ready)continue;
            HRESULT a=context->GetData(r.start.Get(),&r.a,sizeof r.a,D3D11_ASYNC_GETDATA_DONOTFLUSH);
            HRESULT b=context->GetData(r.end.Get(),&r.b,sizeof r.b,D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if(FAILED(a)||FAILED(b)||(a!=S_OK&&a!=S_FALSE)||(b!=S_OK&&b!=S_FALSE))return false;
            r.ready=a==S_OK&&b==S_OK;
            if(r.ready&&!valid(clock,r.a,r.b))return write("invalid_order");
            all=all&&r.ready;
        }
        if(all)return write(skipped?"overflow":used?"complete":"empty");
        if(polls>=64)return write("pending");
        return true;
    }
    bool done()const{return state==Done;}
};
