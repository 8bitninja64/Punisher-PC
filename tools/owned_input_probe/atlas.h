#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

struct InputPacket { uint32_t position,color;std::array<uint8_t,24> bytes; };
static_assert(sizeof(InputPacket)==32);
class OwnedInputAtlas {
    struct Entry {uint32_t position=0,color=0,slot=0;bool valid=false;};
    std::vector<Entry> table;
    std::vector<std::array<uint8_t,24>> versions;
    size_t limit;
public:
    uint64_t hits=0,misses=0,changed=0;
    OwnedInputAtlas(size_t entries,size_t capacity):table(entries),limit(capacity){
        if(!entries||(entries&(entries-1))||!capacity)throw std::runtime_error("atlas bounds");
        versions.reserve(capacity);
    }
    /* Source must already be a valid current snapshot. Never retain its pointer.
     * A changed value gets a new immutable slot; queued old indices remain valid. */
    bool acquire(const InputPacket &source,uint32_t &slot){
        InputPacket owned=source;
        size_t hash=((owned.position>>2)*2654435761u)^((owned.color>>2)*2246822519u);
        for(size_t n=0;n<table.size();++n){
            Entry &entry=table[(hash+n)&(table.size()-1)];
            if(entry.valid&&(entry.position!=owned.position||entry.color!=owned.color))continue;
            if(entry.valid&&!std::memcmp(versions[entry.slot].data(),owned.bytes.data(),24)){
                ++hits;slot=entry.slot;return true;
            }
            if(versions.size()==limit)return false;
            if(entry.valid)++changed;
            slot=uint32_t(versions.size());versions.push_back(owned.bytes);
            entry={owned.position,owned.color,slot,true};++misses;return true;
        }
        return false;
    }
    const std::array<uint8_t,24>& at(uint32_t slot)const{return versions.at(slot);}
    size_t size()const{return versions.size();}
    const void* data_from(size_t first)const{
        if(first>=versions.size())throw std::runtime_error("atlas upload range");
        return versions.data()+first;
    }
    /* Host completion is a caller-owned prerequisite. No automatic eviction or
     * implicit reset exists, so no in-flight slot can silently change identity. */
    void reset_after_completion(){for(auto &e:table)e.valid=false;versions.clear();hits=misses=changed=0;}
};
