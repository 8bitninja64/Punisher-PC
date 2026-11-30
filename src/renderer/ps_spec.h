#pragma once
// Specialised combiner pixel shaders (PUNISHER_PS_SPEC).
//
// The general pixel shader (nv2a.hlsl ps_main) interprets the register
// combiner words at run time. Its stage loop indexes a 16-register array with
// values from the constant buffer, which the GPU keeps in local memory; in
// The Chop Shop the pixel shader was about 9 ms of a 12 ms GPU frame.
// This compiles ps_main again per state with those control words as
// compile-time constants (SPEC_* macros), so the loop unrolls and folds.
// The arithmetic source is unchanged and the same compiler flags are used.
//
// Key: only the values the shader branches on, canonicalised so that values
// the shader never reads (stages past the stage count, the alpha function with
// the test off, ...) do not create extra variants. Dynamic values (factors,
// fog colour, texture scale, alpha reference, bump matrix) stay in the cbuffer.
//
// Variants compile on one below-normal worker thread through the persistent
// shader cache; until a variant is ready the general shader draws (the same
// output), so a new state never stalls a frame. PUNISHER_PS_SPEC=sync compiles
// inline instead (self-test and verification runs).
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "shader_cache.h"

struct PsSpecKey {
    // control[4], stages[8][4], texflags[4], test enable, test func, clip bits,
    // use rc, clear, other input, legacy.
    uint32_t w[4+32+4+7]{};
    bool operator==(const PsSpecKey &o) const {return std::memcmp(w,o.w,sizeof w)==0;}
};
struct PsSpecHash {
    size_t operator()(const PsSpecKey &k) const {
        uint64_t h=1469598103934665603ull;
        for(uint32_t v:k.w){h^=v;h*=1099511628211ull;}
        return size_t(h^(h>>29));
    }
};

// Mirrors the reads in nv2a.hlsl ps_main/combine/texture_stage/texture_sample.
inline PsSpecKey ps_spec_key(const uint32_t control[4],const uint32_t stages[8][4],const uint32_t texflags[4],
                             const uint32_t tests[4],const uint32_t misc[4],float legacy) {
    PsSpecKey k{};uint32_t *w=k.w;
    uint32_t *kc=w,*ks=w+4,*kt=w+36,*kx=w+40;
    kx[4]=misc[1]!=0;                       // clear: the shader returns clearColor
    if(kx[4])return k;
    kx[0]=tests[0]!=0;kx[1]=kx[0]?tests[1]:0; // alpha test, function
    kx[3]=misc[0]!=0;                       // combiners
    if(kx[3]) {
        std::memcpy(kc,control,16);
        const uint32_t n=(control[0]&255)<8?(control[0]&255):8;
        for(uint32_t s=0;s<n;++s)std::memcpy(ks+4*s,stages[s],16);
        uint32_t clip=0;
        for(uint32_t st=0;st<4;++st){
            const uint32_t mode=(control[3]>>(st*5))&31;
            kt[st]=texflags[st]&3;
            if(mode==5)clip|=tests[3]&(15u<<(st*4));
        }
        kx[2]=clip;kx[5]=misc[2]&0x330000u;
    } else {
        kx[6]=legacy!=0;
        if(kx[6])kt[0]=texflags[0]&1;
    }
    return k;
}

struct PsSpecMacros {
    std::string text[11];std::vector<D3D_SHADER_MACRO> list;
    explicit PsSpecMacros(const PsSpecKey &k) {
        auto hex=[](uint32_t v){char b[16];std::snprintf(b,sizeof b,"0x%08Xu",v);return std::string(b);};
        auto vec=[&](const uint32_t *v){return "uint4("+hex(v[0])+","+hex(v[1])+","+hex(v[2])+","+hex(v[3])+")";};
        const uint32_t *w=k.w;
        text[0]=vec(w);
        text[1]="{";for(int s=0;s<8;++s){if(s)text[1]+=",";text[1]+=vec(w+4+4*s);}text[1]+="}";
        text[2]=vec(w+36);
        for(int i=0;i<7;++i)text[3+i]=hex(w[40+i]);
        text[10]="1";
        static const char *names[]={"SPEC_CONTROL","SPEC_STAGES","SPEC_TEXFLAGS","SPEC_TEST_ENABLE","SPEC_TEST_FUNC",
            "SPEC_CLIP_BITS","SPEC_USE_RC","SPEC_CLEAR","SPEC_OTHER_INPUT","SPEC_LEGACY","PUNISHER_PS_SPEC"};
        for(int i=0;i<11;++i)list.push_back({names[i],text[i].c_str()});
        list.push_back({nullptr,nullptr});
    }
};

class PsSpecializer {
    struct Entry {Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;bool failed=false;};
    struct Shared {
        std::mutex lock;std::condition_variable wake;
        std::unordered_map<PsSpecKey,Entry,PsSpecHash> entries;
        std::deque<PsSpecKey> queue;
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        const char *source=nullptr;size_t bytes=0;UINT flags=0;
        ShaderCache cache;
        unsigned long long compiled=0,failures=0;double compile_ms=0;
        bool compile(const PsSpecKey &key,Microsoft::WRL::ComPtr<ID3D11PixelShader> &out) {
            PsSpecMacros macros(key);
            Microsoft::WRL::ComPtr<ID3DBlob> code,error;
            HRESULT hr=cache.compile(source,bytes,"nv2a.hlsl",macros.list.data(),"ps_main","ps_5_0",flags,&code,&error);
            if(error)std::fwrite(error->GetBufferPointer(),1,error->GetBufferSize(),stderr);
            if(FAILED(hr)||FAILED(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&out)))return false;
            return true;
        }
        void run() {
            SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
            for(;;){
                PsSpecKey key;
                {std::unique_lock<std::mutex> g(lock);wake.wait(g,[&]{return !queue.empty();});key=queue.front();queue.pop_front();}
                Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;bool ok=compile(key,ps);
                std::lock_guard<std::mutex> g(lock);auto &e=entries[key];
                if(ok){e.ps=ps;++compiled;}else{e.failed=true;++failures;}
                if(cache.compile_ms>compile_ms+2000||((compiled+failures)&63)==0){compile_ms=cache.compile_ms;
                    std::fprintf(stderr,"[PS SPEC] variants=%llu failed=%llu compile_ms=%.0f cache_hits=%llu\n",compiled,failures,cache.compile_ms,cache.hits);}
            }
        }
    };
    Shared *shared=nullptr; // never freed: the worker may outlive the renderer at exit
    bool sync=false;
    PsSpecKey last{};ID3D11PixelShader *last_ps=nullptr;bool have_last=false,last_final=false;
public:
    std::atomic<unsigned long long> spec_draws{0},fallback_draws{0};
    bool enabled() const {return shared!=nullptr;}
    // mode: "1" async (default when enabled), "sync" inline compiles.
    void init(ID3D11Device *device,const char *source,size_t bytes,UINT flags,const char *mode) {
        if(!mode||!*mode||mode[0]=='0')return;
        sync=std::strcmp(mode,"sync")==0;
        shared=new Shared;shared->device=device;shared->source=source;shared->bytes=bytes;shared->flags=flags;
        if(!sync)std::thread([s=shared]{s->run();}).detach();
        if(const char *path=std::getenv("PUNISHER_PS_SPEC_DUMP"))dump=std::fopen(path,"ab");
    }
    // Returns the specialised shader, or nullptr to use the general one.
    FILE *dump=nullptr; // PUNISHER_PS_SPEC_DUMP: constants of the first draw per new key
    ID3D11PixelShader *lookup(const PsSpecKey &key,const void *constants=nullptr,size_t size=0) {
        if(!shared)return nullptr;
        if(have_last&&last_final&&key==last){(last_ps?spec_draws:fallback_draws).fetch_add(1,std::memory_order_relaxed);return last_ps;}
        ID3D11PixelShader *result=nullptr;bool final=false;
        {
            std::lock_guard<std::mutex> g(shared->lock);
            auto it=shared->entries.find(key);
            if(it==shared->entries.end()){
                if(sync){
                    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;bool ok=shared->compile(key,ps);
                    auto &e=shared->entries[key];if(ok){e.ps=ps;++shared->compiled;}else{e.failed=true;++shared->failures;}
                    result=e.ps.Get();final=true;
                }else{shared->entries.emplace(key,Entry{});shared->queue.push_back(key);shared->wake.notify_one();}
                if(dump&&constants){std::fwrite(constants,1,size,dump);std::fflush(dump);}
            }else{result=it->second.ps.Get();final=result||it->second.failed;}
        }
        last=key;last_ps=result;have_last=true;last_final=final;
        (result?spec_draws:fallback_draws).fetch_add(1,std::memory_order_relaxed);
        return result;
    }
    // Self-test: compile one key now (not entered in the table).
    bool compile_now(const PsSpecKey &key,Microsoft::WRL::ComPtr<ID3D11PixelShader> &out){return shared&&shared->compile(key,out);}
    void report() {
        if(!shared)return;std::lock_guard<std::mutex> g(shared->lock);
        std::fprintf(stderr,"[PS SPEC] variants=%llu failed=%llu pending=%zu compile_ms=%.0f cache_hits=%llu spec_draws=%llu fallback_draws=%llu\n",
            shared->compiled,shared->failures,shared->queue.size(),shared->cache.compile_ms,shared->cache.hits,spec_draws.load(),fallback_draws.load());
    }
};
