#include "recorded_commands.h"
#include <cstdio>
#include <stdexcept>
#include <vector>
using namespace recorded;
static void check(bool v){if(!v)throw std::runtime_error("recorded command regression");}
static uint32_t packet(uint32_t method,uint32_t n=1,bool noninc=false,uint32_t sub=0) {
    return method|(n<<18)|(sub<<13)|(noninc?0x40000000u:0);
}
int main() {
    try {
        std::vector<uint32_t> ram(128);
        auto read=[&](uint32_t at,uint32_t& v){if(at/4>=ram.size())return false;v=ram[at/4];return true;};
        auto run=[&](Cursor& c,uint32_t put,uint32_t budget,auto emit){return walk(c,put,uint32_t(ram.size()*4),budget,read,emit);};
        std::vector<uint32_t> values;
        auto accept=[&](uint32_t,uint32_t m,uint32_t v,uint32_t){values.push_back(m);values.push_back(v);return true;};
        ram[0]=packet(0x480,3);ram[1]=7;ram[2]=8;ram[3]=9;
        Cursor c;
        check(run(c,8,10,accept)==Stop::at_put && c.left==2 && c.pc==8);
        check(run(c,16,1,accept)==Stop::budget && c.left==1 && c.pc==12);
        check(run(c,16,10,accept)==Stop::at_put && c.left==0);
        check(values==std::vector<uint32_t>({0x480,7,0x484,8,0x488,9}));
        // CALL, non-increment packet, RETURN, then old-style jump.
        ram.assign(128,0);ram[0]=0x42;ram[1]=0x20000020;
        ram[16]=packet(0x1800,2,true);ram[17]=0x10000;ram[18]=0x30002;ram[19]=0x20000;
        c={};values.clear();check(run(c,32,30,accept)==Stop::at_put);
        check(c.branches==3 && !c.in_call && values==std::vector<uint32_t>({0x1800,0x10000,0x1800,0x30002}));
        ram[16]=0x82;c={};check(run(c,32,30,accept)==Stop::nested_call && c.pc==64);
        ram[0]=0x20000;c={};check(run(c,32,30,accept)==Stop::orphan_return && c.pc==0);
        ram[0]=0x80000001;c={};check(run(c,32,30,accept)==Stop::bad_address && c.pc==0);
        ram[0]=0x80000000;c={};check(run(c,32,30,accept)==Stop::bad_header);
        ram[0]=packet(0x1ffc,2);c={};check(run(c,32,30,accept)==Stop::bad_header);
        ram[0]=1;c={};check(run(c,32,11,accept)==Stop::budget && c.pc==0 && c.words==11);
        // Block before a software callback; resume only after original work is available.
        ram[0]=packet(0x100);ram[1]=13;ram[2]=1;c={};unsigned calls=0;
        auto blocked=[&](uint32_t,uint32_t,uint32_t,uint32_t){return false;};
        check(run(c,32,20,blocked)==Stop::blocked && c.pc==4 && c.left==1);
        auto patch=[&](uint32_t,uint32_t m,uint32_t v,uint32_t){check(m==0x100&&v==13);++calls;ram[2]=33;return true;};
        check(run(c,32,20,patch)==Stop::at_put && calls==1 && c.pc==32);
        // Owned state, 32-bit indices and array starts must not truncate to 16 bits.
        ram={packet(0x1720),0x1000,packet(0x17fc),6,
             packet(0x1800),0x10000,packet(0x1808),0x123456,
             packet(0x1810),0x01010000,packet(0x17fc),0,
             packet(0x1720),0x2000,packet(0x17fc),6,
             packet(0x1800),0x30002,packet(0x17fc),0};
        c={};Collector collector;
        auto collect=[&](uint32_t s,uint32_t m,uint32_t v,uint32_t at){return collector.emit(s,m,v,at);};
        check(run(c,uint32_t(ram.size()*4),100,collect)==Stop::at_put);
        check(collector.draws.size()==2);
        check(collector.draws[0].indices==std::vector<uint32_t>({0,1,0x123456,0x10000,0x10001}));
        check(collector.draws[0].registers[0x1720/4]==0x1000 && collector.draws[1].registers[0x1720/4]==0x2000);
        check(collector.draws[0].known[0x1720/4] && !collector.draws[0].known[0x1760/4]);
        check(!collector.emit(2,0x100,0,0));
        Collector mid;check(mid.emit(0,0x17fc,6,0));check(mid.emit(0,0x1808,3,4));
        check(!mid.emit(0,0x480,1,8) && mid.current.indices.size()==1);
        std::puts("partial packets, flow, mutable callbacks, fail-closed decoding and owned indexed batches: PASS");
    } catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
