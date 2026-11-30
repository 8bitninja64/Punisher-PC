#include "recorded_commands.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <stdexcept>
int main(int argc,char** argv) {
    try {
        if(argc!=5) throw std::runtime_error("usage: replay_recorded_commands RAM.bin start put word_budget (integers accept 0x)");
        auto number=[](const char* text){size_t used=0;auto n=std::stoull(text,&used,0);if(text[used]||n>UINT32_MAX)throw std::runtime_error("invalid integer");return uint32_t(n);};
        std::ifstream file(argv[1],std::ios::binary|std::ios::ate);
        if(!file || file.tellg()!=64*1024*1024) throw std::runtime_error("expected 64-MiB private physical RAM snapshot");
        std::vector<uint8_t> ram(64*1024*1024);file.seekg(0);file.read(reinterpret_cast<char*>(ram.data()),ram.size());
        if(!file) throw std::runtime_error("incomplete RAM snapshot");
        recorded::Cursor cursor;cursor.pc=number(argv[2]);recorded::Collector collector;
        auto read=[&](uint32_t at,uint32_t& v){if(at>ram.size()-4)return false;std::memcpy(&v,ram.data()+at,4);return true;};
        auto emit=[&](uint32_t s,uint32_t m,uint32_t v,uint32_t at){return collector.emit(s,m,v,at);};
        auto stop=recorded::walk(cursor,number(argv[3]),uint32_t(ram.size()),number(argv[4]),read,emit);
        bool complete=stop==recorded::Stop::at_put && !cursor.left && !cursor.in_call && !collector.current.primitive;
        std::printf("{\n  \"stop\": \"%s\", \"complete\": %s, \"pc\": %u,\n  \"words\": %llu, \"methods\": %llu, \"branches\": %llu,\n",
                    recorded::name(stop),complete?"true":"false",cursor.pc,cursor.words,cursor.methods,cursor.branches);
        std::printf("  \"error\": \"%s\", \"blocked_source\": %u,\n  \"initial_state_complete\": false, \"resource_memory_captured_per_draw\": false,\n  \"draws\": [",
                    collector.error?collector.error:"",collector.blocked_source);
        for(size_t i=0;i<collector.draws.size();++i) {
            const auto& d=collector.draws[i];std::printf("%s\n    {\"primitive\": %u, \"known_registers\": %zu, \"inline_words\": %zu, \"indices\": [",i?",":"",d.primitive,d.known.count(),d.inline_words.size());
            for(size_t j=0;j<d.indices.size();++j)std::printf("%s%u",j?",":"",d.indices[j]);
            std::printf("], \"registers\": {");
            bool comma=false;
            for(size_t r=0;r<d.registers.size();++r)if(d.known[r]) {
                std::printf("%s\"%04X\": %u",comma?", ":"",unsigned(r*4),d.registers[r]);comma=true;
            }
            std::printf("}}");
        }
        std::printf("\n  ]\n}\n");return complete?0:2;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
