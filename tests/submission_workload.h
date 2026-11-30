#pragma once
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <stdexcept>

// Identical synthetic work for both backends. It models submission pressure,
// not gameplay: no game CPU, vertex programs, presentation or target aliasing.
template<class Clear,class Draw,class Complete,class Pixels>
void submission_workload(const char* backend,const char* output,Clear clear,Draw draw,Complete complete,Pixels pixels,
                         unsigned draws=5120,unsigned completion_stride=160) {
    constexpr unsigned frames=12,warmup=2;
    std::array<double,frames> times{};
    for(unsigned frame=0;frame<frames+warmup;++frame){
        auto start=std::chrono::steady_clock::now();
        clear();
        for(unsigned i=0;i<draws;++i){
            draw((i/16)&1);
            if((i+1)%completion_stride==0)complete();
        }
        if(frame>=warmup)times[frame-warmup]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    }
    const auto* p=pixels();uint64_t digest=14695981039346656037ull;
    for(unsigned i=0;i<64*64*4;++i){digest^=p[i];digest*=1099511628211ull;}
    FILE* file=std::fopen(output,"wb");if(!file)throw std::runtime_error("submission pixels output");
    auto bytes=std::fwrite(p,1,64*64*4,file);auto closed=std::fclose(file);
    if(bytes!=64*64*4||closed)throw std::runtime_error("submission pixels write");
    std::printf("[SUBMISSION] {\"backend\":\"%s\",\"frames\":%u,\"warmup\":%u,\"draws_per_frame\":%u,\"completions_per_frame\":%u,\"texture_bytes\":65536,\"digest\":\"%016llX\",\"frame_ms\":[",
        backend,frames,warmup,draws,draws/completion_stride,digest);
    for(unsigned i=0;i<frames;++i)std::printf("%s%.6f",i?",":"",times[i]);
    std::puts("]}");
}
