// Reuse the validated CPU workload, reconstruction and ownership routines.
#define main cpu_probe_unused_main
#include "../owned_input_probe/main.cpp"
#undef main
#include "resident_program.h"
#include "renderdoc_capture.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <map>
#include <cmath>
#include <algorithm>
using Microsoft::WRL::ComPtr;
static void checked(HRESULT hr){if(FAILED(hr))throw std::runtime_error("D3D11 failure "+std::to_string(unsigned(hr)));}
struct CapturedProgram {std::vector<uint32_t> words;std::array<float,768> constants;};
static std::vector<CapturedProgram> load_programs(const char *path,const std::vector<Draw>&draws){
    std::ifstream f(path,std::ios::binary);uint32_t h[2];read(f,h,2);require(h[0]==0x31504749&&h[1]==draws.size(),"program header");
    std::vector<CapturedProgram> result;
    for(const auto &draw:draws){uint32_t n[3];read(f,n,3);require(n[0]==draw.packets.size()&&n[1]==draw.indices.size()&&n[2]&&n[2]<=136,"program dimensions");
        CapturedProgram p;p.words.resize(n[2]*4);read(f,p.words.data(),p.words.size());read(f,p.constants.data(),768);result.push_back(std::move(p));}
    require(f.peek()==EOF,"trailing programs");return result;
}
static ComPtr<ID3DBlob> compile(const std::string &source,const char *profile){ComPtr<ID3DBlob> code,error;
    HRESULT hr=D3DCompile(source.data(),source.size(),"owned_input_capture",nullptr,nullptr,"main",profile,
        D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_IEEE_STRICTNESS,0,&code,&error);
    if(FAILED(hr)&&error)std::fwrite(error->GetBufferPointer(),1,error->GetBufferSize(),stderr);checked(hr);return code;}
struct Gpu {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Buffer> vertices,indices,raw,constants,output,staging;
    ComPtr<ID3D11ShaderResourceView> raw_view;ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11GeometryShader> passthrough;ComPtr<ID3D11Query> completion;
    struct Program {ComPtr<ID3D11VertexShader> shader[2];};std::map<std::vector<uint32_t>,Program> programs;
    UINT output_bytes;bool complete=true;
    uint64_t vertex_upload_bytes=0,index_upload_bytes=0,vertex_upload_calls=0;
    Gpu(size_t points,const std::vector<CapturedProgram>&captured){
        require(points&&points<=1024u*1024u,"stream-output capacity");output_bytes=UINT(points*112);
        ComPtr<IDXGIFactory1> factory;checked(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));ComPtr<IDXGIAdapter1> chosen;SIZE_T best=0;
        for(UINT i=0;;++i){ComPtr<IDXGIAdapter1>a;HRESULT hr=factory->EnumAdapters1(i,&a);if(hr==DXGI_ERROR_NOT_FOUND)break;checked(hr);
            DXGI_ADAPTER_DESC1 desc;checked(a->GetDesc1(&desc));if(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
            if(!chosen||desc.DedicatedVideoMemory>best){chosen=a;best=desc.DedicatedVideoMemory;}}
        require(bool(chosen),"hardware adapter missing");DXGI_ADAPTER_DESC1 desc;checked(chosen->GetDesc1(&desc));std::printf("adapter vendor=%u device=%u\n",desc.VendorId,desc.DeviceId);
        checked(D3D11CreateDevice(chosen.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
        auto buffer=[&](UINT size,UINT bind,D3D11_USAGE usage,UINT cpu,UINT misc,ComPtr<ID3D11Buffer>&out){D3D11_BUFFER_DESC d{};d.ByteWidth=size;d.BindFlags=bind;d.Usage=usage;d.CPUAccessFlags=cpu;d.MiscFlags=misc;checked(device->CreateBuffer(&d,nullptr,&out));};
        UINT vertex_bytes=65536*256;
        if(const char *buffer_option=std::getenv("PUNISHER_GPU_SMALL_VERTEX_BUFFER")){require(std::string(buffer_option)=="1","small buffer option");vertex_bytes=1u<<20;}
        std::printf("baseline_vertex_buffer_bytes=%u\n",vertex_bytes);
        buffer(vertex_bytes,D3D11_BIND_VERTEX_BUFFER,D3D11_USAGE_DYNAMIC,D3D11_CPU_ACCESS_WRITE,0,vertices);
        buffer(65536*4,D3D11_BIND_INDEX_BUFFER,D3D11_USAGE_DYNAMIC,D3D11_CPU_ACCESS_WRITE,0,indices);
        buffer((1u<<18)*24,D3D11_BIND_SHADER_RESOURCE,D3D11_USAGE_DEFAULT,0,D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS,raw);
        buffer(3072,D3D11_BIND_CONSTANT_BUFFER,D3D11_USAGE_DYNAMIC,D3D11_CPU_ACCESS_WRITE,0,constants);
        buffer(output_bytes,D3D11_BIND_STREAM_OUTPUT,D3D11_USAGE_DEFAULT,0,0,output);
        buffer(output_bytes,0,D3D11_USAGE_STAGING,D3D11_CPU_ACCESS_READ,0,staging);
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};view.Format=DXGI_FORMAT_R32_TYPELESS;view.ViewDimension=D3D11_SRV_DIMENSION_BUFFEREX;
        view.BufferEx.NumElements=(1u<<18)*6;view.BufferEx.Flags=D3D11_BUFFEREX_SRV_FLAG_RAW;checked(device->CreateShaderResourceView(raw.Get(),&view,&raw_view));
        D3D11_QUERY_DESC query{D3D11_QUERY_EVENT,0};checked(device->CreateQuery(&query,&completion));
        for(const auto &capture:captured){if(programs.count(capture.words))continue;Program p;
            require(resident_input_mask(capture.words.data(),UINT(capture.words.size()/4))==7,"unexpected program input mask");
            std::string source=resident_vertex_source(capture.words.data(),UINT(capture.words.size()/4),7);
            auto base=compile(source,"vs_5_0");checked(device->CreateVertexShader(base->GetBufferPointer(),base->GetBufferSize(),nullptr,&p.shader[0]));
            if(!layout){D3D11_INPUT_ELEMENT_DESC attrs[3]{};for(UINT a=0;a<3;++a)attrs[a]={"ATTR",a,DXGI_FORMAT_R32G32B32A32_FLOAT,0,a*16,D3D11_INPUT_PER_VERTEX_DATA,0};
                checked(device->CreateInputLayout(attrs,3,base->GetBufferPointer(),base->GetBufferSize(),&layout));}
            std::string entry="ResidentVertex main(VIn i) {";auto where=source.find(entry);require(where!=std::string::npos,"shader wrapper changed");
            source.replace(where,entry.size(),R"(
ByteAddressBuffer inputBytes:register(t0);
ResidentVertex main(uint id:SV_VertexID){
 VIn i;uint a=id*24;
 i.v0=float4(asfloat(inputBytes.Load3(a)),1);
 uint color=inputBytes.Load(a+12);
 i.v1=float4((color>>16)&255,(color>>8)&255,color&255,color>>24)/255.0;
 i.v2=float4(asfloat(inputBytes.Load2(a+16)),0,1);
)");
            auto changed=compile(source,"vs_5_0");checked(device->CreateVertexShader(changed->GetBufferPointer(),changed->GetBufferSize(),nullptr,&p.shader[1]));programs.emplace(capture.words,std::move(p));
        }
        auto geometry=compile(R"(
struct V {float4 pos:POSITION;float4 d0:COLOR0;float4 d1:COLOR1;float4 t0:TEXCOORD0;float4 t1:TEXCOORD1;float4 t2:TEXCOORD2;float4 t3:TEXCOORD3;};
[maxvertexcount(1)]void main(point V v[1],inout PointStream<V> stream){stream.Append(v[0]);}
)","gs_5_0");
        D3D11_SO_DECLARATION_ENTRY fields[]={{0,"POSITION",0,0,4,0},{0,"COLOR",0,0,4,0},{0,"COLOR",1,0,4,0},{0,"TEXCOORD",0,0,4,0},{0,"TEXCOORD",1,0,4,0},{0,"TEXCOORD",2,0,4,0},{0,"TEXCOORD",3,0,4,0}};
        UINT stride=112;checked(device->CreateGeometryShaderWithStreamOutput(geometry->GetBufferPointer(),geometry->GetBufferSize(),fields,7,&stride,1,D3D11_SO_NO_RASTERIZED_STREAM,nullptr,&passthrough));
        context->GSSetShader(passthrough.Get(),nullptr,0);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);context->IASetIndexBuffer(indices.Get(),DXGI_FORMAT_R32_UINT,0);
        context->VSSetConstantBuffers(1,1,constants.GetAddressOf());
    }
    void begin(){require(complete,"previous pass still outstanding");UINT offset=0;context->SOSetTargets(1,output.GetAddressOf(),&offset);complete=false;}
    void upload(ID3D11Buffer *buffer,const void *data,size_t bytes){D3D11_MAPPED_SUBRESOURCE map{};checked(context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&map));std::memcpy(map.pData,data,bytes);context->Unmap(buffer,0);}
    void submit(const Draw &draw,const CapturedProgram &program,uint8_t *memory,OwnedInputAtlas &atlas,Sink &sink,bool candidate,bool stale=false,bool mutate_borrowed=false){
        size_t first=atlas.size();if(!stale)sink.submit(draw,atlas,candidate,memory);
        std::array<uint8_t,12> saved{};
        if(mutate_borrowed){std::memcpy(saved.data(),memory+draw.packets[0].position,12);std::memset(memory+draw.packets[0].position,0,12);}
        ID3D11ShaderResourceView *none=nullptr;context->VSSetShaderResources(0,1,&none);
        if(candidate){
            if(atlas.size()>first){UINT begin=UINT(first*24),end=UINT(atlas.size()*24);D3D11_BOX box{begin,0,0,end,1,1};context->UpdateSubresource(raw.Get(),0,&box,atlas.data_from(first),0,0);vertex_upload_bytes+=end-begin;++vertex_upload_calls;}
            context->VSSetShaderResources(0,1,raw_view.GetAddressOf());context->IASetInputLayout(nullptr);ID3D11Buffer *null=nullptr;UINT zero=0;context->IASetVertexBuffers(0,1,&null,&zero,&zero);
        }else{upload(vertices.Get(),sink.owned.data(),sink.owned.size()*4);vertex_upload_bytes+=sink.owned.size()*4;++vertex_upload_calls;
            UINT stride=48,offset=0;context->IASetInputLayout(layout.Get());context->IASetVertexBuffers(0,1,vertices.GetAddressOf(),&stride,&offset);}
        upload(indices.Get(),sink.indices.data(),sink.indices.size()*4);index_upload_bytes+=sink.indices.size()*4;
        upload(constants.Get(),program.constants.data(),3072);context->VSSetShader(programs.at(program.words).shader[candidate].Get(),nullptr,0);
        context->DrawIndexed(UINT(sink.indices.size()),0,0);
        if(mutate_borrowed)std::memcpy(memory+draw.packets[0].position,saved.data(),12);
    }
    void finish(){context->End(completion.Get());context->Flush();BOOL ready=FALSE;HRESULT hr;auto until=Clock::now()+std::chrono::seconds(10);
        while((hr=context->GetData(completion.Get(),&ready,sizeof ready,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE){require(Clock::now()<until,"GPU completion timeout");SwitchToThread();}
        checked(hr);require(ready!=FALSE,"incomplete GPU event");complete=true;ID3D11Buffer *none=nullptr;UINT zero=0;context->SOSetTargets(1,&none,&zero);}
    void reset(OwnedInputAtlas &atlas){require(complete,"reset before GPU completion");atlas.reset_after_completion();}
    std::vector<float> readback(size_t points){require(complete&&points*112<=output_bytes,"readback state/range");context->CopyResource(staging.Get(),output.Get());D3D11_MAPPED_SUBRESOURCE map{};checked(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map));
        std::vector<float> result(points*28);std::memcpy(result.data(),map.pData,result.size()*4);context->Unmap(staging.Get(),0);return result;}
};
static size_t differences(const std::vector<float>&a,const std::vector<float>&b){require(a.size()==b.size(),"output extent differs");size_t bad=0;
    for(size_t i=0;i<a.size();++i){if(!std::memcmp(&a[i],&b[i],4))continue;
        if(!std::isfinite(a[i])||!std::isfinite(b[i])||std::fabs(a[i]-b[i])>1e-4f+2e-5f*std::fabs(a[i])){
            if(bad<12)std::fprintf(stderr,"difference point=%zu lane=%zu reference=%.9g candidate=%.9g\n",i/28,i%28,a[i],b[i]);++bad;}}
    if(bad)std::fprintf(stderr,"different_components=%zu total_components=%zu\n",bad,a.size());return bad;}
int main(int argc,char **argv)try{
    require(argc==3,"usage: owned_input_gpu workload.bin programs.bin");auto draws=load(argv[1]);auto memory=reconstruct(draws);auto programs=load_programs(argv[2],draws);
    controls();qualify(draws,memory.data());size_t points=0;for(const auto &d:draws)points+=d.indices.size();
    RenderDocCapture capture;require(capture.initialize(),"RenderDoc initialization");
    const char *capture_mode=std::getenv("PUNISHER_GPU_CAPTURE_MODE");
    if(capture_mode){require(std::string(capture_mode)=="0"||std::string(capture_mode)=="1","capture mode must be 0 or 1");require(std::getenv("PUNISHER_RENDERDOC_DLL")!=nullptr,"capture mode requires RenderDoc");}
    Gpu gpu(points,programs);std::vector<float> reference;
    for(unsigned mode=0;mode<2;++mode){OwnedInputAtlas atlas(1u<<18,1u<<18);Sink sink;gpu.begin();for(size_t i=0;i<draws.size();++i){
            bool focused=capture_mode&&mode==unsigned(capture_mode[0]-'0')&&i==239;
            if(focused)require(capture.boundary(gpu.device.Get()),"capture start");
            gpu.submit(draws[i],programs[i],memory.data(),atlas,sink,mode);
            if(focused)require(capture.boundary(gpu.device.Get()),"capture end");
        }gpu.finish();
        auto actual=gpu.readback(points);
        if(const char *dump=std::getenv("PUNISHER_GPU_DUMP")){
            std::ofstream f(std::string(dump)+"_"+std::to_string(mode)+".bin",std::ios::binary);f.write(reinterpret_cast<const char*>(actual.data()),actual.size()*4);require(bool(f),"diagnostic output write");
        }
        if(!mode)reference=std::move(actual);else require(!differences(reference,actual),"captured GPU program outputs differ");}
    require(std::any_of(reference.begin(),reference.end(),[](float v){return std::isfinite(v)&&std::fabs(v)>1;}),"vacuous captured output");
    // Same source changes while earlier GPU work is outstanding. The old atlas
    // version and borrowed-source snapshots must survive until true completion.
    std::vector<float> expected_mutation;const auto &d=draws.front();uint32_t address=d.packets[0].position;float original;std::memcpy(&original,memory.data()+address,4);
    for(unsigned mode=0;mode<3;++mode){OwnedInputAtlas atlas(1u<<18,1u<<18);Sink sink;gpu.begin();gpu.submit(d,programs[0],memory.data(),atlas,sink,mode!=0,false,true);
        bool refused=false;try{gpu.reset(atlas);}catch(const std::runtime_error&){refused=true;}require(refused,"early reset accepted");
        float changed=original+13;std::memcpy(memory.data()+address,&changed,4);gpu.submit(d,programs[0],memory.data(),atlas,sink,mode!=0,mode==2);std::memcpy(memory.data()+address,&original,4);gpu.finish();
        auto actual=gpu.readback(d.indices.size()*2);if(!mode)expected_mutation=std::move(actual);else if(mode==1)require(!differences(expected_mutation,actual),"queued version mutation differs");else {std::fputs("Expected stale-source negative control follows:\n",stderr);require(differences(expected_mutation,actual)>0,"stale-source negative escaped");}}
    std::printf("GPU qualification=pass draws=%zu points=%zu output_floats=%zu queued_mutation=pass borrowed_mutation=pass early_reset=rejected stale_negative=detected tolerance_abs=1e-4 tolerance_rel=2e-5\n",draws.size(),points,reference.size());
    if(capture_mode||std::getenv("PUNISHER_GPU_QUALIFY_ONLY")){std::puts("Diagnostic qualification only; timings skipped.");return 0;}
    CpuPlacement placement;
    for(unsigned warm=0;warm<2;++warm)for(unsigned pair=0;pair<4;++pair)for(unsigned order=0;order<2;++order){unsigned mode=order^(pair&1);OwnedInputAtlas atlas(1u<<18,1u<<18);Sink sink;
        gpu.begin();for(size_t i=0;i<draws.size();++i)gpu.submit(draws[i],programs[i],memory.data(),atlas,sink,mode);gpu.finish();
        gpu.vertex_upload_bytes=gpu.index_upload_bytes=gpu.vertex_upload_calls=0;double submit_ms=0;uint64_t cpu_begin=cpu_ticks();auto begin=Clock::now();constexpr unsigned repeats=8;
        for(unsigned repeat=0;repeat<repeats;++repeat){auto submit_begin=Clock::now();if(mode&&!warm)gpu.reset(atlas);gpu.begin();for(size_t i=0;i<draws.size();++i)gpu.submit(draws[i],programs[i],memory.data(),atlas,sink,mode);
            submit_ms+=std::chrono::duration<double,std::milli>(Clock::now()-submit_begin).count();gpu.finish();}
        auto end=Clock::now();uint64_t cpu_end=cpu_ticks();require(!differences(reference,gpu.readback(points)),"timed GPU output differs");
        std::printf("{\"warm_repeat\":%u,\"pair\":%u,\"candidate\":%u,\"passes\":%u,\"submit_ms\":%.6f,\"total_ms\":%.6f,\"thread_cpu_ms\":%.6f,\"vertex_upload_bytes\":%llu,\"vertex_upload_calls\":%llu,\"index_upload_bytes\":%llu}\n",warm,pair,mode,repeats,submit_ms,std::chrono::duration<double,std::milli>(end-begin).count(),double(cpu_end-cpu_begin)/10000,gpu.vertex_upload_bytes,gpu.vertex_upload_calls,gpu.index_upload_bytes);
    }
    std::puts("Isolated captured vertex-program stream-output workload; no pixel/texture pipeline, guest barriers, renderer coalescing or native FPS claim.");return 0;
}catch(const std::exception&e){std::fprintf(stderr,"ERROR: %s\n",e.what());return 1;}
