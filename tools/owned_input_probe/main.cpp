#include "atlas.h"
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
extern "C" void reference_decode(const void*,float*);
extern "C" void reference_decode_split(const void*,uint32_t,uint32_t,float*);
using Clock=std::chrono::steady_clock;
struct CpuPlacement {
    DWORD_PTR previous;
    CpuPlacement(){DWORD_PTR process,system;require_api(GetProcessAffinityMask(GetCurrentProcess(),&process,&system));
        DWORD_PTR selected=process&(~process+1);previous=SetThreadAffinityMask(GetCurrentThread(),selected);require_api(previous!=0);
        std::printf("benchmark_affinity_mask=%llu\n",static_cast<unsigned long long>(selected));}
    static void require_api(bool ok){if(!ok)throw std::runtime_error("CPU placement API failed");}
    ~CpuPlacement(){SetThreadAffinityMask(GetCurrentThread(),previous);}
};
static uint64_t cpu_ticks(){FILETIME created,exit,kernel,user;
    CpuPlacement::require_api(GetThreadTimes(GetCurrentThread(),&created,&exit,&kernel,&user));
    return (uint64_t(kernel.dwHighDateTime)<<32)+kernel.dwLowDateTime+(uint64_t(user.dwHighDateTime)<<32)+user.dwLowDateTime;}
static uint64_t cycles(){ULONG64 value;CpuPlacement::require_api(QueryThreadCycleTime(GetCurrentThread(),&value));return value;}
struct Draw {std::vector<InputPacket> packets;std::vector<uint32_t> indices;std::vector<float> expected;};
static void require(bool condition,const char *message){if(!condition)throw std::runtime_error(message);}
template<class T> static void read(std::ifstream &f,T *out,size_t n){
    f.read(reinterpret_cast<char*>(out),n*sizeof(T));require(bool(f),"truncated workload");
}
static std::vector<Draw> load(const char *path){
    std::ifstream f(path,std::ios::binary);uint32_t h[2];read(f,h,2);
    require(h[0]==0x31544149&&h[1]>0&&h[1]<=512,"workload header");std::vector<Draw> draws;
    for(unsigned i=0;i<h[1];++i){uint32_t n[2];read(f,n,2);
        require(n[0]>0&&n[0]<=21844&&n[1]>=n[0]&&n[1]<=21844,"workload bounds");
        Draw d;d.packets.resize(n[0]);d.indices.resize(n[1]);d.expected.resize(n[0]*12);
        read(f,d.packets.data(),n[0]);read(f,d.indices.data(),n[1]);read(f,d.expected.data(),n[0]*12);
        for(auto index:d.indices)require(index<n[0],"index range");draws.push_back(std::move(d));
    }
    require(f.peek()==EOF,"trailing workload");return draws;
}
static void controls(){
    OwnedInputAtlas a(8,3);InputPacket p{16,32,{}};uint32_t old,same,changed,last;
    require(a.acquire(p,old),"first acquire");require(a.acquire(p,same)&&same==old,"reuse");
    p.bytes[17]=31;require(a.acquire(p,changed)&&changed!=old,"mutation invalidation");
    require(a.at(old)[17]==0&&a.at(changed)[17]==31,"outstanding version changed");
    p.bytes[17]=72;require(a.at(changed)[17]==31,"borrowed mutation leaked");
    require(a.acquire(p,last)&&last!=changed,"second version");p.bytes[0]=1;
    require(!a.acquire(p,same),"capacity was not bounded");require(a.at(old)[0]==0,"failed insertion changed old version");
    a.reset_after_completion();require(a.acquire(p,same)&&same==0,"explicit completion reset");
    OwnedInputAtlas tiny(1,8);require(tiny.acquire(p,old),"tiny insert");p.position+=4;
    require(!tiny.acquire(p,same),"full hash table escaped bound");
    std::puts("controls=pass mutation ownership outstanding_versions capacity hash_capacity explicit_reset");
}
static std::vector<uint8_t> reconstruct(const std::vector<Draw>&draws){
    std::vector<uint8_t> memory(64u<<20),written(64u<<20);
    auto put=[&](uint32_t address,const uint8_t *source,size_t bytes){
        require(address&&uint64_t(address)+bytes<=memory.size(),"reconstruction range");
        for(size_t i=0;i<bytes;++i){require(!written[address+i]||memory[address+i]==source[i],"conflicting reconstructed source bytes");memory[address+i]=source[i];written[address+i]=1;}
    };
    for(const auto &draw:draws)for(const auto &p:draw.packets){put(p.position,p.bytes.data(),12);put(p.color,p.bytes.data()+12,4);put(p.position+12,p.bytes.data()+16,8);}
    return memory;
}
static InputPacket gather(const uint8_t *memory,const InputPacket &key){
    InputPacket owned;owned.position=key.position;owned.color=key.color;
    std::memcpy(owned.bytes.data(),memory+key.position,12);
    std::memcpy(owned.bytes.data()+12,memory+key.color,4);
    std::memcpy(owned.bytes.data()+16,memory+key.position+12,8);
    return owned;
}
static void qualify(const std::vector<Draw>&draws,const uint8_t *memory){
    OwnedInputAtlas atlas(1u<<18,1u<<18);uint64_t checked=0;float decoded[12];
    for(const auto &d:draws){std::vector<uint32_t> slots;
        for(size_t v=0;v<d.packets.size();++v){
            reference_decode(&d.packets[v],decoded);
            require(!std::memcmp(decoded,d.expected.data()+v*12,48),"reconstructed raw bytes do not decode exactly");
            reference_decode_split(memory,d.packets[v].position,d.packets[v].color,decoded);
            require(!std::memcmp(decoded,d.expected.data()+v*12,48),"split-source reconstruction differs");
            InputPacket current=gather(memory,d.packets[v]);
            require(current.bytes==d.packets[v].bytes,"gathered source bytes differ");
            uint32_t slot;require(atlas.acquire(current,slot),"qualification capacity");slots.push_back(slot);
            InputPacket owned{0,0,atlas.at(slot)};reference_decode(&owned,decoded);
            require(!std::memcmp(decoded,d.expected.data()+v*12,48),"cached value differs");checked+=48;
        }
        for(auto index:d.indices){InputPacket owned{0,0,atlas.at(slots[index])};reference_decode(&owned,decoded);
            require(!std::memcmp(decoded,d.expected.data()+index*12,48),"remapped topology differs");}
    }
    std::printf("qualification=pass draws=%zu compared_bytes=%llu unique=%zu hits=%llu changed=%llu\n",draws.size(),checked,atlas.size(),atlas.hits,atlas.changed);
}
struct Sink {
    std::vector<float> expanded,owned;
    std::vector<uint32_t> slots,indices;
    uint64_t decoded_bytes=0,new_raw_bytes=0,observations=0;
    void submit(const Draw&d,OwnedInputAtlas &atlas,bool candidate,const uint8_t *memory){
        if(candidate){size_t before=atlas.size();slots.resize(d.packets.size());
            for(size_t v=0;v<d.packets.size();++v){InputPacket current=gather(memory,d.packets[v]);require(atlas.acquire(current,slots[v]),"timed capacity");}
            indices.resize(d.indices.size());for(size_t i=0;i<d.indices.size();++i)indices[i]=slots[d.indices[i]];
            new_raw_bytes+=(atlas.size()-before)*24;
        }else{
            expanded.resize(d.packets.size()*12);
            for(size_t v=0;v<d.packets.size();++v)reference_decode_split(memory,d.packets[v].position,d.packets[v].color,expanded.data()+v*12);
            owned.assign(expanded.begin(),expanded.end());indices.assign(d.indices.begin(),d.indices.end());decoded_bytes+=owned.size()*4;
        }
        observations+=d.packets.size();
    }
};
int main(int argc,char **argv)try{
    require(argc==2,"usage: owned_input_probe workload.bin");auto draws=load(argv[1]);auto memory=reconstruct(draws);controls();qualify(draws,memory.data());
    CpuPlacement placement;
    for(unsigned warm=0;warm<2;++warm)for(unsigned pair=0;pair<4;++pair)for(unsigned order=0;order<2;++order){
        unsigned candidate=order^(pair&1);OwnedInputAtlas atlas(1u<<18,1u<<18);Sink sink;
        for(const auto &draw:draws)sink.submit(draw,atlas,candidate,memory.data()); // warm allocations, not a measured pass
        sink.decoded_bytes=sink.new_raw_bytes=sink.observations=0;
        constexpr unsigned repeats=128;uint64_t cpu_begin=cpu_ticks(),cycles_begin=cycles();auto begin=Clock::now();
        for(unsigned repeat=0;repeat<repeats;++repeat){
            if(candidate&&!warm)atlas.reset_after_completion();
            for(const auto &draw:draws)sink.submit(draw,atlas,candidate,memory.data());
        }
        auto end=Clock::now();uint64_t cycles_end=cycles(),cpu_end=cpu_ticks();const auto &last=draws.back();
        if(!candidate)require(sink.owned.size()==last.expected.size()&&!std::memcmp(sink.owned.data(),last.expected.data(),last.expected.size()*4)&&sink.indices==last.indices,"timed reference result");
        else for(size_t i=0;i<last.indices.size();++i){
            InputPacket p{0,0,atlas.at(sink.indices[i])};float decoded[12];reference_decode(&p,decoded);
            require(!std::memcmp(decoded,last.expected.data()+last.indices[i]*12,48),"timed candidate result");
        }
        std::printf("{\"warm_repeat\":%u,\"pair\":%u,\"candidate\":%u,\"passes\":%u,\"ms\":%.6f,\"thread_cpu_ms\":%.6f,\"thread_cycles\":%llu,\"observations\":%llu,\"decoded_bytes\":%llu,\"new_raw_bytes\":%llu}\n",
            warm,pair,candidate,repeats,std::chrono::duration<double,std::milli>(end-begin).count(),double(cpu_end-cpu_begin)/10000,cycles_end-cycles_begin,sink.observations,sink.decoded_bytes,sink.new_raw_bytes);
    }
    std::puts("CPU-only reconstruction/ownership gate. No GPU, game FPS, or guest write-tracking proof.");return 0;
}catch(const std::exception&e){std::fprintf(stderr,"ERROR: %s\n",e.what());return 1;}
