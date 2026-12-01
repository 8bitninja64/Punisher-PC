// Differential transport check against the actual production pusher. Rendering
// and host register publication are outside this probe's comparison contract.
#include "recorded_commands.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
std::vector<uint8_t> ram(64*1024*1024);
using Method=std::array<uint32_t,3>;
std::vector<Method> reference;
volatile uint32_t get_register;
bool patch_callback=false;
void check(bool ok){if(!ok)throw std::runtime_error("command delivery mismatch");}
void word(uint32_t at,uint32_t value){check(at<=ram.size()-4);std::memcpy(ram.data()+at,&value,4);}
uint32_t packet(uint32_t m,uint32_t n,bool noninc=false,uint32_t sub=0){return m|(n<<18)|(sub<<13)|(noninc?0x40000000:0);}
void mutate(uint32_t method,uint32_t value){if(patch_callback&&method==0x100&&value==13)word(0x1008,0x1021);}
}
extern "C" {
ptrdiff_t xbox_GetMemoryOffset(){return ptrdiff_t(reinterpret_cast<uintptr_t>(ram.data())-0x80000000ull);}
volatile uint32_t* xbox_Nv2aRegPtr(uint32_t at){return at==0x800044?&get_register:nullptr;}
void nv2a_pb_exec_method(uint32_t s,uint32_t m,uint32_t v){reference.push_back({s,m,v});mutate(m,v);}
int nv2a_pb_exec_constant_word(uint32_t,uint32_t){return 0;}
unsigned nv2a_pb_exec_register_span(unsigned s,unsigned m,const uint32_t *p,unsigned n){(void)s;(void)m;(void)p;(void)n;return 0;}
unsigned nv2a_pb_exec_run(unsigned s,unsigned m,int ni,const uint32_t *p,unsigned n){(void)s;(void)m;(void)ni;(void)p;(void)n;return 0;}
void nv2a_pb_exec_submit(){}
void nv2a_pb_exec_report(){}
void xbox_Nv2aAckBusyBits(){}
void nv2a_pb_exec_walk_begin(){}
void nv2a_pb_resync(uint32_t);
void nv2a_pb_scan(uint32_t);
}
static uint64_t compare(uint32_t start,const std::vector<uint32_t>& puts) {
    auto original=ram;reference.clear();get_register=start;nv2a_pb_resync(start);
    std::vector<size_t> sizes;
    for(auto put:puts){
        // Production yields after long batches. This fixture only supplies
        // bounded, valid streams; its independent cap also rejects stuck loops.
        unsigned attempts=0;
        do {check(++attempts<128);nv2a_pb_scan(put);}while(get_register!=put);
        sizes.push_back(reference.size());
    }
    auto expected_memory=ram;ram=original;
    recorded::Cursor cursor;cursor.pc=start;std::vector<Method> candidate;
    auto read=[](uint32_t at,uint32_t& value){if(at>ram.size()-4)return false;std::memcpy(&value,ram.data()+at,4);return true;};
    auto emit=[&](uint32_t s,uint32_t m,uint32_t v,uint32_t){candidate.push_back({s,m,v});mutate(m,v);return true;};
    for(size_t i=0;i<puts.size();++i){
        recorded::Stop stopped;unsigned attempts=0;
        do {check(++attempts<100000);stopped=recorded::walk(cursor,puts[i],uint32_t(ram.size()),17,read,emit);}while(stopped==recorded::Stop::budget);
        check(stopped==recorded::Stop::at_put && cursor.pc==puts[i]);
        check(candidate.size()==sizes[i]);
        check(std::equal(candidate.begin(),candidate.end(),reference.begin()));
    }
    check(ram==expected_memory && !cursor.left && !cursor.in_call);
    return candidate.size();
}
int main(int argc,char** argv) {
    try {
        _putenv_s("RECOMP_PB_EXEC","1");
        if(argc==4){
            std::ifstream input(argv[1],std::ios::binary|std::ios::ate);
            check(input && input.tellg()==ram.size());input.seekg(0);
            input.read(reinterpret_cast<char*>(ram.data()),ram.size());check(bool(input));
            auto number=[](const char* s){size_t n=0;auto v=std::stoull(s,&n,0);check(!s[n]&&v<=UINT32_MAX);return uint32_t(v);};
            auto methods=compare(number(argv[2]),{number(argv[3])});
            std::printf("historical production/adapter delivery: %llu identical method triples PASS\n",methods);return 0;
        }
        check(argc==1);uint32_t seed=0x714ac931;uint64_t total=0;
        auto random=[&](){seed=1664525*seed+1013904223;return seed;};
        for(unsigned trial=0;trial<128;++trial){
            uint32_t at=0x1000;
            std::vector<uint32_t> puts;
            for(unsigned p=0;p<24;++p){
                uint32_t n=random()%24+1,sub=random()%8,method=(random()%256)*4;
                word(at,packet(method,n,(random()&1)!=0,sub));at+=4;
                for(uint32_t v=0;v<n;++v){word(at,random());at+=4;if(v==n/2)puts.push_back(at);}
            }
            // Two calls to the same subroutine, then an old jump to a new jump.
            word(at,0x8002);word(at+4,0x8002);word(at+8,0x20009000);
            word(0x8000,packet(0xb80,4));for(unsigned v=0;v<4;++v)word(0x8004+v*4,random());
            word(0x8014,0x20000);word(0x9000,0xa001);puts.push_back(0xa000);
            total+=compare(0x1000,puts);
        }
        // Cross the production yield budget and the adapter's smaller budget.
        for(uint32_t i=0;i<70001;++i){word(0x1000+i*8,packet(0x100,1));word(0x1004+i*8,0);}
        total+=compare(0x1000,{0x1000+70001*8});
        // Both consumers must see an accepted callback's mutation immediately.
        patch_callback=true;word(0x1000,packet(0x100,1));word(0x1004,13);word(0x1008,0x1001);
        total+=compare(0x1000,{0x1020});
        std::printf("production/adapter delivery: 128 streams, partial PUTs, flow, yield, mutation; %llu identical triples PASS\n",total);
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}

/* Isolated fixture: no runtime service is installed. */
extern "C" void punisher_pfb_service_scope(int open) {(void)open;}
