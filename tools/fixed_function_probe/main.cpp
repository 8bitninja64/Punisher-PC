#include "cases.h"
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
using Microsoft::WRL::ComPtr;
static_assert(sizeof(FixedCase)==8448&&offsetof(FixedCase,composite)==8192&&offsetof(FixedCase,flags)==8416&&offsetof(FixedCase,aa)==8432);
static_assert(sizeof(FixedResult)==144);
static void check(HRESULT hr,const char *label){if(FAILED(hr)){std::fprintf(stderr,"%s: %08x\n",label,unsigned(hr));throw std::runtime_error(label);}}
static bool equivalent(float a,float b){return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=2e-5f*std::max(1.f,std::abs(a));}
static void save(const std::wstring &path,const void *data,size_t bytes){
    FILE *f=_wfopen(path.c_str(),L"wbx");if(!f)throw std::runtime_error("exclusive evidence output");
    bool ok=std::fwrite(data,1,bytes,f)==bytes;if(std::fclose(f)||!ok)throw std::runtime_error("evidence write");
}
int wmain(int argc,wchar_t **argv){try{
    if(argc<2)return 2;bool flip=false;const wchar_t *dump=nullptr;
    for(int i=2;i<argc;++i){if(!wcscmp(argv[i],L"--flip"))flip=true;
        else if(!wcscmp(argv[i],L"--dump")&&i+1<argc)dump=argv[++i];else return 2;}
    unsigned n=fixed_case_count();std::vector<FixedCase> cases(n);std::vector<FixedResult> expected(n),observed(n);
    if(!fixed_cases(cases.data(),expected.data(),flip))throw std::runtime_error("CPU oracle controls");
    ComPtr<IDXGIFactory1> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI factory");
    ComPtr<IDXGIAdapter1> chosen;SIZE_T memory=0;
    for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> a;HRESULT hr=factory->EnumAdapters1(i,&a);if(hr==DXGI_ERROR_NOT_FOUND)break;check(hr,"enumerate adapter");
        DXGI_ADAPTER_DESC1 d{};check(a->GetDesc1(&d),"adapter properties");if(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
        if(!chosen||d.DedicatedVideoMemory>memory){chosen=a;memory=d.DedicatedVideoMemory;}}
    if(!chosen)throw std::runtime_error("no hardware adapter");
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;D3D_FEATURE_LEVEL level;
    check(D3D11CreateDevice(chosen.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,&level,&context),"hardware device");
    ComPtr<IDXGIDevice> dxgi;check(device.As(&dxgi),"DXGI device");ComPtr<IDXGIAdapter> adapter;check(dxgi->GetAdapter(&adapter),"adapter");DXGI_ADAPTER_DESC desc{};check(adapter->GetDesc(&desc),"adapter description");
    char name[256];WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,name,sizeof name,nullptr,nullptr);std::printf("GPU: %s feature=%x\n",name,unsigned(level));
    ComPtr<ID3DBlob> code,errors;HRESULT compiled=D3DCompileFromFile(argv[1],nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_IEEE_STRICTNESS,0,&code,&errors);
    if(errors)std::fwrite(errors->GetBufferPointer(),1,errors->GetBufferSize(),stderr);check(compiled,"HLSL compile");
    ComPtr<ID3D11ComputeShader> shader;check(device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader),"compute shader");
    D3D11_BUFFER_DESC input_desc{};input_desc.ByteWidth=UINT(cases.size()*sizeof(FixedCase));input_desc.Usage=D3D11_USAGE_IMMUTABLE;
    input_desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;input_desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    D3D11_SUBRESOURCE_DATA input_data{cases.data(),0,0};ComPtr<ID3D11Buffer> input;check(device->CreateBuffer(&input_desc,&input_data,&input),"input buffer");
    D3D11_SHADER_RESOURCE_VIEW_DESC view_desc{};view_desc.Format=DXGI_FORMAT_R32_TYPELESS;view_desc.ViewDimension=D3D11_SRV_DIMENSION_BUFFEREX;
    view_desc.BufferEx.NumElements=input_desc.ByteWidth/4;view_desc.BufferEx.Flags=D3D11_BUFFEREX_SRV_FLAG_RAW;
    ComPtr<ID3D11ShaderResourceView> view;check(device->CreateShaderResourceView(input.Get(),&view_desc,&view),"input view");
    D3D11_BUFFER_DESC output_desc{};output_desc.ByteWidth=n*sizeof(FixedResult);output_desc.Usage=D3D11_USAGE_DEFAULT;
    output_desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;output_desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;output_desc.StructureByteStride=sizeof(FixedResult);
    ComPtr<ID3D11Buffer> output;check(device->CreateBuffer(&output_desc,nullptr,&output),"output buffer");
    ComPtr<ID3D11UnorderedAccessView> uav;check(device->CreateUnorderedAccessView(output.Get(),nullptr,&uav),"output view");
    D3D11_BUFFER_DESC staging_desc=output_desc;staging_desc.Usage=D3D11_USAGE_STAGING;staging_desc.BindFlags=0;staging_desc.MiscFlags=0;staging_desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;check(device->CreateBuffer(&staging_desc,nullptr,&staging),"staging buffer");
    uint32_t dimensions[4]={n,0,0,0};D3D11_BUFFER_DESC constant_desc{};constant_desc.ByteWidth=16;constant_desc.Usage=D3D11_USAGE_IMMUTABLE;constant_desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA constant_data{dimensions,0,0};ComPtr<ID3D11Buffer> constants;check(device->CreateBuffer(&constant_desc,&constant_data,&constants),"dimensions");
    auto *raw_view=view.Get();auto *raw_uav=uav.Get();auto *raw_constant=constants.Get();context->CSSetShader(shader.Get(),nullptr,0);
    context->CSSetShaderResources(0,1,&raw_view);context->CSSetUnorderedAccessViews(0,1,&raw_uav,nullptr);context->CSSetConstantBuffers(0,1,&raw_constant);
    context->Dispatch((n+63)/64,1,1);context->CopyResource(staging.Get(),output.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
    check(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped),"offline readback");std::memcpy(observed.data(),mapped.pData,n*sizeof(FixedResult));context->Unmap(staging.Get(),0);
    if(dump){save(std::wstring(dump)+L".inputs.bin",cases.data(),cases.size()*sizeof(FixedCase));
        save(std::wstring(dump)+L".cpu.bin",expected.data(),expected.size()*sizeof(FixedResult));
        save(std::wstring(dump)+L".gpu.bin",observed.data(),observed.size()*sizeof(FixedResult));}
    unsigned bad=0,valid=0,invalid=0,color_bytes=0,prepared_w_errors=0,max_case=0,max_lane=0;double max_abs=0,max_scaled=0;
    for(unsigned i=0;i<n;++i){if(expected[i].valid[0])++valid;else ++invalid;
        if(std::memcmp(expected[i].valid,observed[i].valid,16)){if(bad++<8)std::printf("valid mismatch case=%u\n",i);continue;}
        if(cases[i].flags[3]&&expected[i].valid[0]&&std::memcmp(expected[i].values+3,observed[i].values+3,4)){++bad;++prepared_w_errors;}
        for(unsigned k=0;k<32;++k){float a=expected[i].values[k],b=observed[i].values[k];double difference=std::abs(double(a)-b);
            if(difference>max_abs){max_abs=difference;max_case=i;max_lane=k;}max_scaled=std::max(max_scaled,difference/std::max(1.,std::abs(double(a))));
            if(!equivalent(a,b)){if(bad++<8)std::printf("value mismatch case=%u lane=%u cpu=%.9g gpu=%.9g\n",i,k,a,b);}
            if(k>=4&&k<8&&unsigned(a*255)!=unsigned(b*255))++color_bytes;
        }
    }
    if(equivalent(0,1))throw std::runtime_error("mutation control");
    std::printf("{\"cases\":%u,\"flip\":%u,\"valid\":%u,\"invalid\":%u,\"failures\":%u,\"quantized_color_differences\":%u,\"prepared_w_errors\":%u,\"max_abs\":%.12g,\"max_scaled\":%.12g,\"max_case\":%u,\"max_lane\":%u,\"max_cpu\":%.9g,\"max_gpu\":%.9g,\"shader_bytes\":%llu}\n",n,flip,valid,invalid,bad,color_bytes,prepared_w_errors,max_abs,max_scaled,max_case,max_lane,expected[max_case].values[max_lane],observed[max_case].values[max_lane],(unsigned long long)code->GetBufferSize());
    return bad?1:0;
}catch(const std::exception &e){std::fprintf(stderr,"probe failed: %s\n",e.what());return 1;}}
