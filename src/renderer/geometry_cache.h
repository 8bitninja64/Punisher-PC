#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

// Immutable host buffers for repeated, already-owned resident inputs. A sampled
// key selects a candidate ONLY; every input/index byte must match before reuse.
// First sightings use the existing dynamic upload. Admission on a second sighting
// avoids creating GPU objects for geometry that changes on every submission.
class GeometryCache {
public:
    struct Entry {
        std::vector<uint8_t> vertices,indices;
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertex_buffer,index_buffer;
        uint64_t touched=0;
        UINT stride=0;
        bool failed=false;
    };
    struct Stats {
        uint64_t hits=0,misses=0,collisions=0,evictions=0,creations=0;
        uint64_t compared_bytes=0,created_bytes=0,resident_bytes=0;
    } stats;
private:
    std::map<uint64_t,Entry> entries;
    uint64_t serial=0;
    const size_t byte_limit,entry_limit;
    size_t snapshot_bytes=0;
    static void mix(uint64_t &key,uint64_t value) {key^=value;key*=1099511628211ull;}
    static void sample(uint64_t &key,const void *data,size_t bytes) {
        mix(key,bytes);if(!bytes)return;
        const auto *p=static_cast<const uint8_t*>(data);
        size_t count=std::min<size_t>(16,bytes);
        for(size_t start:{size_t(0),(bytes-count)/2,bytes-count})
            for(size_t i=0;i<count;++i)mix(key,p[start+i]);
    }
    static void sample_vertex(uint64_t &key,const void *data,size_t bytes,size_t stride) {
        mix(key,bytes);if(!bytes)return;
        const auto *p=static_cast<const uint8_t*>(data);
        size_t count=std::min(stride,bytes);
        for(size_t start:{size_t(0),(bytes-count)/2,bytes-count})
            for(size_t i=0;i<count;i+=8){uint64_t word=0;
                std::memcpy(&word,p+start+i,std::min<size_t>(8,count-i));mix(key,word);}
    }
    void erase(std::map<uint64_t,Entry>::iterator it) {
        size_t bytes=it->second.vertices.size()+it->second.indices.size();
        snapshot_bytes-=bytes;
        if(it->second.vertex_buffer)stats.resident_bytes-=bytes;
        entries.erase(it);
    }
public:
    explicit GeometryCache(size_t bytes=64*1024*1024,size_t count=512):byte_limit(bytes),entry_limit(count){}
    // Offline replay retains the old key for comparison. Neither key authorizes
    // reuse without the full byte comparison below.
    static uint64_t lookup_key(const void *vertices,size_t vertex_bytes,const void *indices,size_t index_bytes,UINT stride,bool wide=false) {
        uint64_t key=14695981039346656037ull;mix(key,stride);
        if(wide)sample_vertex(key,vertices,vertex_bytes,stride);else sample(key,vertices,vertex_bytes);
        sample(key,indices,index_bytes);return key;
    }
    Entry *find(ID3D11Device *device,const void *vertices,size_t vertex_bytes,
                const void *indices,size_t index_bytes,UINT stride) {
        if(!vertex_bytes||vertex_bytes>byte_limit||index_bytes>byte_limit-vertex_bytes||!entry_limit)return nullptr;
        uint64_t key=lookup_key(vertices,vertex_bytes,indices,index_bytes,stride,true);
        auto it=entries.find(key);
        if(it!=entries.end()) {
            auto &e=it->second;
            bool match=e.stride==stride&&e.vertices.size()==vertex_bytes&&e.indices.size()==index_bytes;
            if(match){stats.compared_bytes+=vertex_bytes;match=!std::memcmp(e.vertices.data(),vertices,vertex_bytes);}
            if(match&&index_bytes){stats.compared_bytes+=index_bytes;match=!std::memcmp(e.indices.data(),indices,index_bytes);}
            if(match) {
                e.touched=++serial;
                if(e.failed)return nullptr;
                if(!e.vertex_buffer) {
                    D3D11_BUFFER_DESC d{};d.ByteWidth=UINT(vertex_bytes);d.Usage=D3D11_USAGE_IMMUTABLE;d.BindFlags=D3D11_BIND_VERTEX_BUFFER;
                    D3D11_SUBRESOURCE_DATA initial{};initial.pSysMem=e.vertices.data();
                    HRESULT result=device->CreateBuffer(&d,&initial,&e.vertex_buffer);
                    if(SUCCEEDED(result)&&index_bytes){d.ByteWidth=UINT(index_bytes);d.BindFlags=D3D11_BIND_INDEX_BUFFER;initial.pSysMem=e.indices.data();
                        result=device->CreateBuffer(&d,&initial,&e.index_buffer);}
                    if(FAILED(result)){e.vertex_buffer.Reset();e.index_buffer.Reset();e.failed=true;return nullptr;}
                    ++stats.creations;stats.created_bytes+=vertex_bytes+index_bytes;stats.resident_bytes+=vertex_bytes+index_bytes;
                }
                ++stats.hits;return &e;
            }
            // Even an intentional sampled-key collision cannot authorize reuse.
            ++stats.collisions;erase(it);
        }
        ++stats.misses;
        while(entries.size()>=entry_limit||snapshot_bytes>byte_limit-vertex_bytes-index_bytes) {
            auto oldest=std::min_element(entries.begin(),entries.end(),[](const auto &a,const auto &b){return a.second.touched<b.second.touched;});
            erase(oldest);++stats.evictions;
        }
        auto &e=entries[key];e.stride=stride;e.touched=++serial;
        const auto *v=static_cast<const uint8_t*>(vertices);e.vertices.assign(v,v+vertex_bytes);
        if(index_bytes){const auto *i=static_cast<const uint8_t*>(indices);e.indices.assign(i,i+index_bytes);}
        snapshot_bytes+=vertex_bytes+index_bytes;
        return nullptr;
    }
};
