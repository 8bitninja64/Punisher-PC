// Offline diagnostic only. Unmodified MIT SDK generator is linked separately.
#include "gpu/shaders.h"
#include "resident_program.h"
extern "C" {
#include "nv2a_vsh_interp.h"
}
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <stdexcept>
#include <chrono>
#include <thread>
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
struct Record {
    uint32_t magic,start,context,count;
    uint32_t program[136][4];
    float constants[192][4],input[16][4];
    Nv2aVshOutput expected;
};
static_assert(sizeof(Record)==5648);
void check(HRESULT hr) {if(FAILED(hr))throw std::runtime_error("D3D failure "+std::to_string(uint32_t(hr)));}
Record read(const fs::path& path) {
    Record r{};
    if(fs::file_size(path)!=sizeof r)throw std::runtime_error("Invalid record size");
    std::ifstream f(path,std::ios::binary);f.read(reinterpret_cast<char*>(&r),sizeof r);
    if(!f||r.magic!=0x56534332||r.context||r.start>=136||!r.count||r.count>136-r.start)
        throw std::runtime_error("Invalid record header");
    for(unsigned i=0;i<r.count;++i)
        if(bool(r.program[r.start+i][3]&1)!=(i==r.count-1))throw std::runtime_error("Invalid program terminator");
    return r;
}
std::string raw_shader(const Record& r,bool packed=false) {
    std::vector<uint32_t> words;
    for(unsigned i=0;i<r.count;++i)for(auto w:r.program[r.start+i])words.push_back(w);
    uint16_t mask=packed?resident_input_mask(words.data(),r.count):0xffff;
    if(!mask)mask=1;
    unsigned attributes=0;for(unsigned i=0;i<16;++i)attributes+=(mask>>i)&1;
    std::string source=gpu::VertexProgramHlsl(words,mask);
    // Compare raw NV2A outputs, not the SDK's raster-space conversion or fog factor.
    // Retain the original instruction body; replace only its IO wrapper/epilogue.
    const std::string entry="VOut main(VIn i) {";
    auto at=source.find(entry),tail=source.rfind("    VOut o;");
    if(at==std::string::npos||tail==std::string::npos||tail<=at)throw std::runtime_error("Generator wrapper changed");
    source.erase(tail);
    // The working interpreter initializes unwritten secondary-color alpha to 1.
    // Upstream initializes the entire secondary color to 0. Keep this explicit
    // at the adapter boundary: 24/32 captured vertices exposed the difference.
    const std::string secondary="oD1 = 0,";
    auto color=source.find(secondary);
    if(color==std::string::npos)throw std::runtime_error("Generator color initialization changed");
    source.replace(color,secondary.size(),"oD1 = float4(0,0,0,1),");
    source.replace(at,entry.size(),"struct Raw { float4 p,d0,d1,fog,t0,t1,t2,t3; };\nRaw run(VIn i) {");
    source+="Raw o; o.p=oPos; o.d0=saturate(oD0); o.d1=saturate(oD1); o.fog=oFog; "
            "o.t0=oT0; o.t1=oT1; o.t2=oT2; o.t3=oT3; return o; }\n"
            "struct Inputs { float4 v["+std::to_string(attributes)+"]; };\nStructuredBuffer<Inputs> inputs:register(t0);\n"
            "RWStructuredBuffer<Raw> outputs:register(u0);\n[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID) { "
            "uint count,stride; outputs.GetDimensions(count,stride); if(id.x>=count)return; VIn i;\n";
    for(unsigned i=0,slot=0;i<16;++i)if(mask&(1u<<i))source+="i.v"+std::to_string(i)+"=inputs[id.x].v["+std::to_string(slot++)+"];\n";
    source+="outputs[id.x]=run(i); }\n";
    return source;
}
struct Gpu {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Buffer> constants,input,output,staging;
    ComPtr<ID3D11ShaderResourceView> srv;
    ComPtr<ID3D11UnorderedAccessView> uav;
    std::map<std::string,ComPtr<ID3D11ComputeShader>> shaders;
    unsigned capacity;
    bool packed;unsigned input_stride=256;
    Gpu(bool warp,unsigned size=1,bool compact=false):capacity(size),packed(compact) {
        D3D_FEATURE_LEVEL level;
        ComPtr<IDXGIAdapter1> chosen;
        if(!warp) {
            ComPtr<IDXGIFactory1> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));SIZE_T memory=0;
            for(UINT i=0;;++i) {
                ComPtr<IDXGIAdapter1> candidate;if(factory->EnumAdapters1(i,&candidate)==DXGI_ERROR_NOT_FOUND)break;
                DXGI_ADAPTER_DESC1 info{};check(candidate->GetDesc1(&info));
                if(info.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
                if(!chosen||info.DedicatedVideoMemory>memory){chosen=candidate;memory=info.DedicatedVideoMemory;}
            }
            if(!chosen)throw std::runtime_error("No hardware adapter");
        }
        check(D3D11CreateDevice(chosen.Get(),warp?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,
              D3D11_SDK_VERSION,&device,&level,&context));
        ComPtr<IDXGIDevice> dxgi;check(device.As(&dxgi));ComPtr<IDXGIAdapter> adapter;check(dxgi->GetAdapter(&adapter));
        DXGI_ADAPTER_DESC desc{};check(adapter->GetDesc(&desc));
        std::cout<<"adapter vendor="<<desc.VendorId<<" device="<<desc.DeviceId<<" warp="<<warp<<"\n";
        D3D11_BUFFER_DESC b{};b.ByteWidth=3072;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check(device->CreateBuffer(&b,nullptr,&constants));
        b.ByteWidth=256*capacity;b.BindFlags=D3D11_BIND_SHADER_RESOURCE;b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;b.StructureByteStride=256;
        check(device->CreateBuffer(&b,nullptr,&input));check(device->CreateShaderResourceView(input.Get(),nullptr,&srv));
        b.ByteWidth=128*capacity;b.BindFlags=D3D11_BIND_UNORDERED_ACCESS;b.StructureByteStride=128;
        check(device->CreateBuffer(&b,nullptr,&output));check(device->CreateUnorderedAccessView(output.Get(),nullptr,&uav));
        b.BindFlags=0;b.MiscFlags=0;b.StructureByteStride=0;b.Usage=D3D11_USAGE_STAGING;b.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        check(device->CreateBuffer(&b,nullptr,&staging));
    }
    std::vector<Nv2aVshOutput> run(const Record& r,const fs::path& artifact) {
        auto source=raw_shader(r,packed);
        auto& shader=shaders[source];
        if(!shader) {
            std::ofstream(artifact)<<source;
            ComPtr<ID3DBlob> code,errors;
            HRESULT hr=D3DCompile(source.data(),source.size(),"vertex_replay",nullptr,nullptr,"main","cs_5_0",
                                  D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_IEEE_STRICTNESS,0,&code,&errors);
            if(errors)std::cerr.write(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize());
            check(hr);check(device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader));
        }
        context->UpdateSubresource(constants.Get(),0,nullptr,r.constants,0,0);
        uint16_t mask=packed?resident_input_mask(&r.program[r.start][0],r.count):0xffff;if(!mask)mask=1;
        unsigned attributes=0;for(unsigned i=0;i<16;++i)attributes+=(mask>>i)&1;
        if(input_stride!=attributes*16){
            ID3D11ShaderResourceView* none=nullptr;context->CSSetShaderResources(0,1,&none);srv.Reset();input.Reset();
            input_stride=attributes*16;D3D11_BUFFER_DESC b{};b.ByteWidth=capacity*input_stride;b.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;b.StructureByteStride=input_stride;
            check(device->CreateBuffer(&b,nullptr,&input));check(device->CreateShaderResourceView(input.Get(),nullptr,&srv));
        }
        std::vector<float> inputs(capacity*attributes*4);float* destination=inputs.data();
        for(unsigned i=0;i<capacity;++i)for(unsigned attr=0;attr<16;++attr)if(mask&(1u<<attr)){
            std::memcpy(destination,r.input[attr],16);destination+=4;}
        context->UpdateSubresource(input.Get(),0,nullptr,inputs.data(),0,0);
        context->CSSetConstantBuffers(0,1,constants.GetAddressOf());context->CSSetShaderResources(0,1,srv.GetAddressOf());
        context->CSSetUnorderedAccessViews(0,1,uav.GetAddressOf(),nullptr);context->CSSetShader(shader.Get(),nullptr,0);
        context->Dispatch((capacity+63)/64,1,1);context->CopyResource(staging.Get(),output.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};check(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
        std::vector<Nv2aVshOutput> result(capacity);std::memcpy(result.data(),mapped.pData,capacity*sizeof(Nv2aVshOutput));
        context->Unmap(staging.Get(),0);return result;
    }
    double resident_ms(unsigned repeats) {
        // Inputs/constants/shader are already bound by the validated warmup.
        // GPU elapsed time excludes upload, readback and host submission cost.
        ComPtr<ID3D11Query> disjoint,start,end;
        D3D11_QUERY_DESC d{D3D11_QUERY_TIMESTAMP_DISJOINT,0};check(device->CreateQuery(&d,&disjoint));
        d.Query=D3D11_QUERY_TIMESTAMP;check(device->CreateQuery(&d,&start));check(device->CreateQuery(&d,&end));
        context->Begin(disjoint.Get());context->End(start.Get());
        for(unsigned i=0;i<repeats;++i)context->Dispatch((capacity+63)/64,1,1);
        context->End(end.Get());context->End(disjoint.Get());context->Flush();
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        auto wait=[&](ID3D11Query* query,void* value,unsigned size) {
            HRESULT hr;
            while((hr=context->GetData(query,value,size,0))==S_FALSE) {
                if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("GPU timestamp timeout");
                std::this_thread::yield();
            }
            check(hr);
        };
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT data{};UINT64 a,b;
        wait(disjoint.Get(),&data,sizeof data);wait(start.Get(),&a,sizeof a);wait(end.Get(),&b,sizeof b);
        if(data.Disjoint||!data.Frequency||b<a)throw std::runtime_error("Invalid GPU timestamp interval");
        return double(b-a)*1000/data.Frequency;
    }
};
int main(int argc,char** argv) try {
    if(argc<3){std::cerr<<"vertex_compare CORPUS_DIR OUTPUT_DIR [--warp] [--batch]\n";return 2;}
    fs::path corpus=argv[1],output=argv[2];
    if(fs::exists(output))throw std::runtime_error("Refusing to overwrite output directory");
    fs::create_directories(output);
    bool warp=false,batch=false,packed=false;
    for(int i=3;i<argc;++i) {
        if(std::string(argv[i])=="--warp")warp=true;
        else if(std::string(argv[i])=="--batch")batch=true;
        else if(std::string(argv[i])=="--packed")packed=true;
        else throw std::runtime_error("Unknown option");
    }
    Gpu gpu(warp,1,packed);
    std::vector<fs::path> files;
    for(auto& p:fs::directory_iterator(corpus))if(p.path().filename().string().starts_with("vertex")&&p.path().extension()==".bin")files.push_back(p.path());
    std::sort(files.begin(),files.end());
    if(files.empty())throw std::runtime_error("Empty corpus");
    std::ofstream csv(output/"comparison.csv");csv<<"file,cpu_exact,mismatched_components,max_abs_error\n";
    unsigned cpu_bad=0,gpu_bad=0,components=0;
    double max_xy=0,max_depth=0,max_other=0;
    for(auto& path:files) {
        auto r=read(path);
        nv2a_vsh_set_load_slot(0);for(auto& ins:r.program)for(auto word:ins)nv2a_vsh_program_word(word);
        nv2a_vsh_set_start_slot(r.start);nv2a_vsh_set_cxt_write(0);
        for(unsigned i=0;i<192;++i)nv2a_vsh_set_constant(i,r.constants[i]);
        Nv2aVshOutput cpu{};bool exact=nv2a_vsh_run(r.input,&cpu)&&!std::memcmp(&cpu,&r.expected,sizeof cpu);
        if(!exact)++cpu_bad;
        auto result=gpu.run(r,output/(path.stem().string()+".hlsl"))[0];
        const float *a=reinterpret_cast<const float*>(&r.expected),*b=reinterpret_cast<const float*>(&result);
        unsigned bad=0;double max_error=0;
        for(unsigned i=0;i<32;++i) {
            double delta=std::abs(double(a[i])-b[i]);
            bool match=std::isfinite(a[i])&&std::isfinite(b[i])&&delta<=1e-4+2e-5*std::abs(double(a[i]));
            if(!match&&std::memcmp(a+i,b+i,4)==0)match=true;
            if(!match){++bad;std::cout<<path.filename().string()<<" component "<<i<<" cpu="<<a[i]<<" gpu="<<b[i]<<"\n";}
            if(std::isfinite(delta))max_error=std::max(max_error,delta);
            if(std::isfinite(delta)) {
                if(i<2)max_xy=std::max(max_xy,delta);
                else if(i==2)max_depth=std::max(max_depth,delta);
                else max_other=std::max(max_other,delta);
            }
        }
        if(bad)++gpu_bad;components+=bad;
        csv<<path.filename().string()<<','<<exact<<','<<bad<<','<<max_error<<'\n';
    }
    std::cout<<"records="<<files.size()<<" programs="<<gpu.shaders.size()<<" cpu_mismatch="<<cpu_bad
             <<" gpu_mismatch="<<gpu_bad<<" components="<<components<<" tolerance_abs=0.0001 relative=0.00002\n";
    std::cout<<"max_xy_pixels="<<max_xy<<" max_raw_depth="<<max_depth<<" max_other="<<max_other<<"\n";
    if(batch&&!cpu_bad&&!gpu_bad) {
        std::ofstream timings(output/"batch.csv");timings<<"file,vertices,repeats,cpu_ms,gpu_with_upload_readback_ms,gpu_resident_only_ms\n";
        std::map<std::string,bool> seen;
        for(auto& path:files) {
            auto r=read(path);if(seen[raw_shader(r)])continue;seen[raw_shader(r)]=true;
            nv2a_vsh_set_load_slot(0);for(auto& ins:r.program)for(auto w:ins)nv2a_vsh_program_word(w);
            nv2a_vsh_set_start_slot(r.start);for(unsigned i=0;i<192;++i)nv2a_vsh_set_constant(i,r.constants[i]);
            for(unsigned size:{64u,256u,1024u,4096u}) {
                Gpu batched(warp,size,packed);
                auto outputs=batched.run(r,output/(path.stem().string()+"_batch.hlsl"));
                // Every lane in this synthetic repeated-input workload must agree.
                for(auto& value:outputs) {
                    const float *a=reinterpret_cast<const float*>(&r.expected),*b=reinterpret_cast<const float*>(&value);
                    for(unsigned i=0;i<32;++i)if(!std::isfinite(a[i])||!std::isfinite(b[i])||std::abs(double(a[i])-b[i])>1e-4+2e-5*std::abs(double(a[i])))
                        throw std::runtime_error("Batch output mismatch");
                }
                constexpr unsigned repeats=20;
                using Clock=std::chrono::steady_clock;
                auto start=Clock::now();Nv2aVshOutput cpu;
                for(unsigned j=0;j<repeats;++j)for(unsigned k=0;k<size;++k)nv2a_vsh_run(r.input,&cpu);
                double cpu_ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                start=Clock::now();
                for(unsigned j=0;j<repeats;++j)batched.run(r,output/"unused.hlsl");
                double gpu_ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                double resident_ms=batched.resident_ms(repeats);
                timings<<path.filename().string()<<','<<size<<','<<repeats<<','<<cpu_ms<<','<<gpu_ms<<','<<resident_ms<<'\n';
            }
        }
        std::cout<<"Batch timings include input construction, upload, dispatch, complete readback; synthetic repeated inputs only.\n";
    }
    return cpu_bad||gpu_bad?1:0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
