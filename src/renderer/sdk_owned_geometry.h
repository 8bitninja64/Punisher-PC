#pragma once
#include "gpu/vertex.h"
#include <cstring>
#include <stdexcept>

// Offline SDK adapter boundary. Assemble may borrow guest streams and indices,
// or its own temporary conversion vectors. A queued draw must own both. No
// textures/constants/state are claimed by this geometry-only snapshot.
class SdkOwnedGeometry {
    gpu::Assembled shape_;
    std::array<std::vector<uint8_t>,16> buffers_;
    std::vector<uint8_t> indices_;
public:
    explicit SdkOwnedGeometry(const gpu::Assembled& source) {
        if(source.buffer_count>16)throw std::runtime_error("invalid SDK buffer count");
        shape_.regs=source.regs;shape_.vertex_count=source.vertex_count;
        shape_.topology=source.topology;shape_.strip=source.strip;
        shape_.pretransformed=source.pretransformed;shape_.decode=source.decode;
        shape_.elements=source.elements;shape_.buffer_count=source.buffer_count;
        shape_.index16=source.index16;shape_.index_count=source.index_count;
        shape_.draw_count=source.draw_count;shape_.base_vertex=source.base_vertex;
        uint64_t total=uint64_t(source.index_count)*(source.index16?2:4);
        for(uint32_t i=0;i<source.buffer_count;++i)total+=source.buffers[i].bytes;
        if(total>64*1024*1024)throw std::runtime_error("SDK geometry snapshot exceeds budget");
        for(uint32_t i=0;i<source.buffer_count;++i){
            const auto& b=source.buffers[i];
            if(b.bytes&&!b.src)throw std::runtime_error("missing SDK vertex source");
            if(b.bytes)buffers_[i].assign(b.src,b.src+b.bytes);
            shape_.buffers[i]={nullptr,b.bytes,b.stride};
        }
        if(source.index_count){
            if(!source.index_src)throw std::runtime_error("missing SDK index source");
            const auto* p=static_cast<const uint8_t*>(source.index_src);
            indices_.assign(p,p+size_t(source.index_count)*(source.index16?2:4));
        }
    }
    // View pointers stay valid only while this owner remains alive and unmoved.
    // Copies/moves of the owner are safe: view rebuilds every borrowed pointer.
    gpu::Assembled view() const {
        auto result=shape_;
        for(uint32_t i=0;i<result.buffer_count;++i)result.buffers[i].src=buffers_[i].data();
        result.index_src=indices_.empty()?nullptr:indices_.data();
        return result;
    }
};
