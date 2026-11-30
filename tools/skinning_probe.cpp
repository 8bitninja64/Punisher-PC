// Bounded offline opportunity test. The candidate is not used by the game.
#include "nv2a_skinning.h"
#include <immintrin.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

struct Input { unsigned mode; float matrix[64], position[4], weights[4]; };
__declspec(noinline) void reference(const Input& in, float* out) {
    nv2a_skin_transform_scalar(in.mode,in.matrix,in.position,in.weights,out);
}
__declspec(noinline) void candidate(const Input& in, float* out) {
    nv2a_skin_transform(in.mode,in.matrix,in.position,in.weights,out);
}
using Transform=void (*)(const Input&,float*);
volatile float sink;
double measure(Transform fn,const std::vector<Input>& inputs) {
    float out[4]; float sum=0;
    auto start=std::chrono::steady_clock::now();
    for (int repeat=0;repeat<256;++repeat)
        for (const auto& in:inputs) { fn(in,out); sum+=out[0]; }
    sink=sum;
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
}
int main() {
    unsigned rng=0x8ec17321;
    auto next=[&]() { rng=rng*1664525+1013904223; return float(int(rng>>16)-32768)/4096; };
    std::vector<Input> inputs(8192);
    for (size_t i=0;i<inputs.size();++i) {
        auto& in=inputs[i]; in.mode=unsigned(i%7);
        for (float& x:in.matrix) x=next();
        for (float& x:in.position) x=next();
        for (float& x:in.weights) x=next();
        in.position[3]=(i&1) ? 1.0f : 0.0f;
        float a[4],b[4]; reference(in,a); candidate(in,b);
        if (std::memcmp(a,b,sizeof(a))) { std::printf("Mismatch at %zu mode %u\n",i,in.mode); return 1; }
    }
    std::puts("8192 finite position/normal cases, all seven modes: bitwise equal");
    // Alternate order so neither implementation always gets the warm second run.
    for (int round=0;round<6;++round) {
        double a,b;
        if (round&1) { b=measure(candidate,inputs); a=measure(reference,inputs); }
        else { a=measure(reference,inputs); b=measure(candidate,inputs); }
        std::printf("round %d scalar_ms %.3f simd_ms %.3f speedup %.3f\n",round,a,b,a/b);
    }
}
