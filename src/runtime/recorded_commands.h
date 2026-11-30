#pragma once
#include <array>
#include <bitset>
#include <cstdint>
#include <vector>

// Offline/adapter transport. Packet masks follow the pinned NV2A pusher contract
// (xboxrecomp/src/kernel/nv2a_pb_scan.c); no guest code or bytes are embedded here.
namespace recorded {
enum class Stop { at_put, budget, blocked, bad_address, bad_header, nested_call, orphan_return };
inline const char* name(Stop s) {
    switch(s) {
    case Stop::at_put:return "at_put"; case Stop::budget:return "budget";
    case Stop::blocked:return "blocked"; case Stop::bad_address:return "bad_address";
    case Stop::bad_header:return "bad_header"; case Stop::nested_call:return "nested_call";
    case Stop::orphan_return:return "orphan_return";
    } return "invalid";
}
struct Cursor {
    uint32_t pc=0, ret=0, left=0, method=0, subchannel=0;
    bool in_call=false, nonincrement=false;
    uint64_t words=0, methods=0, branches=0;
};
// read(address, value) must reject unavailable memory. emit(subchannel, method,
// value, source) returns false BEFORE side effects to defer an unsupported method.
// Reads happen just in time: accepted callbacks may patch subsequent commands.
template<class Read, class Emit>
Stop walk(Cursor& c,uint32_t put,uint32_t bytes,uint32_t budget,Read read,Emit emit) {
    auto valid=[&](uint32_t a){return !(a&3) && bytes>=4 && a<=bytes-4;};
    if ((put&3) || put>bytes) return Stop::bad_address;
    while(c.pc!=put) {
        if(!valid(c.pc)) return Stop::bad_address;
        if(!budget) return Stop::budget;
        uint32_t value;
        if(!read(c.pc,value)) return Stop::bad_address;
        if(c.left) {
            if(!emit(c.subchannel,c.method,value,c.pc)) return Stop::blocked;
            c.pc+=4; --c.left; if(!c.nonincrement) c.method+=4;
            ++c.methods;
        } else {
            uint32_t target=0; bool branch=false,call=false;
            if((value&0xe0000003u)==0x20000000u) { target=value&0x1ffffffcu;branch=true; }
            else if((value&3u)==1u) { target=value&~3u;branch=true; }
            else if((value&3u)==2u) { target=value&~3u;branch=true;call=true; }
            if(branch) {
                if(!valid(target)) return Stop::bad_address;
                if(call && c.in_call) return Stop::nested_call;
                if(call) { c.ret=c.pc+4;c.in_call=true; }
                c.pc=target;++c.branches;
            } else if((value&0xffff0003u)==0x00020000u) {
                if(!c.in_call) return Stop::orphan_return;
                c.pc=c.ret;c.in_call=false;++c.branches;
            } else {
                if(value&0xa0030003u) return Stop::bad_header;
                uint32_t count=(value>>18)&0x7ff,method=value&0x1ffc;
                bool nonincrement=(value&0x40000000u)!=0;
                if(!nonincrement && count && method+(count-1)*4>0x1ffc) return Stop::bad_header;
                c.left=count;c.method=method;c.subchannel=(value>>13)&7;
                c.nonincrement=nonincrement;c.pc+=4;
            }
        }
        --budget;++c.words;
    }
    return Stop::at_put;
}

struct Draw {
    uint32_t primitive=0;
    std::vector<uint32_t> indices;
    std::vector<uint32_t> inline_words;
    std::array<uint32_t,2048> registers{};
    std::bitset<2048> known;
};
// Owns command state at END. Unknown initial registers stay explicitly unknown;
// a mid-frame snapshot is not a complete graphics replay. No resource pointers
// are dereferenced here and texture/vertex memory ownership is a separate gate.
struct Collector {
    Draw current;
    std::vector<Draw> draws;
    const char* error=nullptr;
    uint32_t blocked_source=0;
    bool emit(uint32_t sub,uint32_t method,uint32_t value,uint32_t source) {
        auto fail=[&](const char* why){error=why;blocked_source=source;return false;};
        if((method&3) || method>=8192) return fail("invalid method address");
        if(sub) return fail("non-3D subchannel requires an adapter");
        if(method==0x100 && value) return fail("software method requires the original guest callback");
        if(method==0x17fc) {
            if(value) {
                if(current.primitive) return fail("nested primitive");
                current.primitive=value;
            } else {
                if(!current.primitive) return fail("primitive end without begin");
                if(draws.size()==16384) return fail("draw capture limit");
                draws.push_back(current);current.primitive=0;
                current.indices.clear();current.inline_words.clear();
            }
        } else if(method==0x1800 || method==0x1808 || method==0x1810 || method==0x1818) {
            if(!current.primitive) return fail("vertex data outside primitive");
            if(current.indices.size()+current.inline_words.size()>1048576-256) return fail("draw size limit");
            if(method==0x1818) {
                if(!current.indices.empty()) return fail("mixed inline and array draw");
                current.inline_words.push_back(value);
            } else {
                if(!current.inline_words.empty()) return fail("mixed inline and array draw");
                if(method==0x1800) {current.indices.push_back(value&0xffff);current.indices.push_back(value>>16);}
                if(method==0x1808) current.indices.push_back(value);
                if(method==0x1810) for(uint32_t i=0;i<(value>>24)+1;++i) current.indices.push_back((value&0xffffff)+i);
            }
        } else {
            // State changes after vertex emission need an execution flush, not a
            // retrospective update to earlier vertices. Leave this case explicit.
            if(current.primitive && (!current.indices.empty() || !current.inline_words.empty()) && method!=0x100)
                return fail("state change inside populated primitive requires ordered execution");
            current.registers[method/4]=value;current.known.set(method/4);
        }
        return true;
    }
};
}
