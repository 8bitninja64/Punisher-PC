// Executes the original, unedited statically recompiled fixup routine on synthetic
// records. This is separate from a full runtime boot or a historical RAM replay.
#include "cpu/x86_context.h"
#include "recorded_commands.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
extern "C" void __imp__sub_00321950(X86Context&,uint8_t*);
int main() {
    try {
        std::array<uint8_t,65536> memory{};
        auto write=[&](uint32_t a,uint32_t v){std::memcpy(memory.data()+a,&v,4);};
        auto read=[&](uint32_t a){uint32_t v;std::memcpy(&v,memory.data()+a,4);return v;};
        auto check=[](bool x){if(!x)throw std::runtime_error("translated fixup mismatch");};
        // Two records: one copies an unaligned seven-byte fixup, one only patches a return.
        write(0x1000,0xe0000100);write(0x1004,0x1020);write(0x1008,0x2000);
        write(0x100c,0x3000);write(0x1010,0x4000);
        write(0x1020,0x180);write(0x1024,0xffffffff);write(0x1028,0x2004);
        write(0x3000,7);write(0x3004,3);
        for(unsigned i=0;i<7;++i)memory[0x3008+i]=uint8_t(i+10);
        write(0x300f,0xffffffff);
        X86Context ctx{};ctx.eax=0x1000;ctx.esp=0xff00;ctx.ebx=11;ctx.ebp=12;ctx.esi=13;ctx.edi=14;
        __imp__sub_00321950(ctx,memory.data());
        check(ctx.esp==0xff04 && ctx.ebx==11 && ctx.ebp==12 && ctx.esi==13 && ctx.edi==14);
        check(read(0x2000)==0x101 && read(0x2004)==0x181);
        check(read(0x1000)==0xa0000100 && read(0x1004)==0xffffffff && read(0x1024)==0xffffffff);
        check(!std::memcmp(memory.data()+0x4003,memory.data()+0x3008,7));
        check(memory[0x4002]==0 && memory[0x400a]==0);
        // Connect original translated mutation to the bounded walker, not a guessed jump.
        write(0,0x00040100);write(4,13);write(8,1); // stale self-loop
        write(0x1000,0x20);write(0x1004,0xffffffff);write(0x1008,8);
        recorded::Cursor cursor;unsigned callbacks=0;
        auto reader=[&](uint32_t a,uint32_t& v){if(a>memory.size()-4)return false;v=read(a);return true;};
        auto callback=[&](uint32_t s,uint32_t m,uint32_t v,uint32_t){
            check(s==0 && m==0x100 && v==13);ctx.eax=0x1000;ctx.esp=0xff00;ctx.df=0;
            __imp__sub_00321950(ctx,memory.data());++callbacks;return true;
        };
        check(recorded::walk(cursor,0x20,uint32_t(memory.size()),32,reader,callback)==recorded::Stop::at_put);
        check(callbacks==1 && read(8)==0x21);
        std::puts("original translated fixup: linked records, odd-byte copies, flags, stack and ordered replay callback PASS");
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
