// Actual SDK D3D12 clear/draw/readback with a hidden test window and synthetic
// guest memory. This fixture supplies host settings/window/memory transport;
// all rendering, shader generation, uploads, GPU waits and readbacks are SDK code.
#include <windows.h>
#include <objbase.h>
#include <imgui.h>
#include <backends/imgui_impl_win32.h>
#include <backends/imgui_impl_dx12.h>
#include "app/app.h"
#include "gpu/backend.h"
#include "gpu/texture.h"
#include "kernel/kernel.h"
#include "recorded_commands.h"
#include <cstdarg>
#include <cstdio>
#include <stdexcept>
#include <vector>
#include "submission_workload.h"
namespace kernel {uint8_t* g_base;}
namespace mem {uint32_t VirtualFromPhysical(uint32_t pa){return pa<kPhysicalSize?kContiguousBase|pa:pa;}}
namespace logx {
void Write(Level,const char* fmt,...){va_list a;va_start(a,fmt);std::vfprintf(stderr,fmt,a);va_end(a);std::fputc('\n',stderr);}
}
namespace app {
static HWND window;
Settings& Get(){static Settings s=[](){Settings v;v.vsync=false;v.fps_cap=0;v.custom_textures=false;return v;}();return s;}
void* Window(){return window;}
float RenderScale(uint32_t){return 1;}
bool Widescreen(){return false;}
std::filesystem::path ExeDir(){return std::filesystem::current_path();}
std::recursive_mutex& UiLock(){static std::recursive_mutex lock;return lock;}
const GameInfo kGame{};
}
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static void submission_probe(gpu::Backend& backend,gpu::State s,const char* output) {
    struct Vertex{float x,y,z,w;uint32_t color;float u,v;};
    const Vertex vertices[]={{8,8,.5f,1,~0u,.5f,.5f},{56,8,.5f,1,~0u,.5f,.5f},{8,56,.5f,1,~0u,.5f,.5f}};
    std::memcpy(kernel::HostPtr(0x80003000),vertices,sizeof vertices);
    kernel::W32(0x80002004,0x3000);s.streams[0]={0x80002000,sizeof(Vertex)};s.vs_handle=0x144;
    s.simple[gpu::kMColorWriteEnable/4]=0x01010101;s.rs[gpu::kRsFillMode]=0x1B02;
    s.simple[gpu::kMSrcBlend/4]=1;s.simple[gpu::kMDestBlend/4]=0;s.simple[gpu::kMBlendOp/4]=0x8006;
    s.textures[0]=0x80004000;kernel::W32(0x80004000,0x40000);kernel::W32(0x80004004,0x200000);
    kernel::W32(0x8000400c,0x1220);kernel::W32(0x80004010,127|(127<<12)|(7u<<24));
    for(unsigned i=0;i<128*128;++i)kernel::W32(0x80200000+i*4,0xFF40A0C0);
    auto& stage=s.tss[0];stage[gpu::kTssColorOp]=stage[gpu::kTssAlphaOp]=4; // modulate texture * diffuse
    stage[gpu::kTssColorArg1]=stage[gpu::kTssAlphaArg1]=2;stage[gpu::kTssColorArg2]=stage[gpu::kTssAlphaArg2]=0;
    stage[gpu::kTssAddressU]=stage[gpu::kTssAddressV]=3;stage[gpu::kTssMinFilter]=stage[gpu::kTssMagFilter]=1;
    submission_workload("sdk_d3d12_exact",output,[&]{backend.Clear(s,0,nullptr,gpu::kClearTarget,0xFF102030,1,0);},
        [&](unsigned blend){s.simple[gpu::kMBlendEnable/4]=blend;backend.Draw(s,5,0,3,nullptr);},
        [&]{backend.Sync(0x80100000,64*64*4);},[&]{return static_cast<const uint8_t*>(kernel::HostPtr(0x80100000));});
}
int main(int argc,char** argv) {
    try {
        const bool submission=argc==3&&!std::strcmp(argv[1],"--submission");
        check(argc==1||submission||(argc==2&&!std::strcmp(argv[1],"--reference-textures")),"unknown fixture argument");
        _putenv_s("PUNISHER_SDK_EXACT_TEXTURES",argc==1||submission?"1":"");
        CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        WNDCLASSW wc{};wc.lpfnWndProc=DefWindowProcW;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"PunisherSdkGpuFixture";
        check(RegisterClassW(&wc)!=0,"register test window");
        app::window=CreateWindowExW(0,wc.lpszClassName,L"SDK graphics fixture",WS_OVERLAPPEDWINDOW,0,0,80,100,nullptr,nullptr,wc.hInstance,nullptr);
        check(app::window!=nullptr,"create hidden test window");
        ImGui::CreateContext();check(ImGui_ImplWin32_Init(app::window),"ImGui window init");
        std::vector<uint8_t> memory(4*1024*1024);
        kernel::g_base=reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(memory.data())-0x80000000ull);
        auto backend=gpu::CreateBackend();check(backend&&backend->Init(64,64),"SDK D3D12 initialization");
        gpu::State s;s.viewport={0,0,64,64,0,1};
        s.rt={0x80001000,0x100000,0x1220,63|(63<<12)|(3u<<24)};
        kernel::W32(s.rt.header,0x50000);kernel::W32(s.rt.header+4,s.rt.data);
        kernel::W32(s.rt.header+12,s.rt.format);kernel::W32(s.rt.header+16,s.rt.size);
        if(submission){submission_probe(*backend,s,argv[2]);backend->Flush();ImGui_ImplDX12_Shutdown();backend.reset();
            ImGui_ImplWin32_Shutdown();ImGui::DestroyContext();DestroyWindow(app::window);UnregisterClassW(wc.lpszClassName,wc.hInstance);CoUninitialize();return 0;}
        backend->Clear(s,0,nullptr,gpu::kClearTarget,0xFF123456,1,0);
        backend->Sync(0x80100000,64*64*4);
        for(unsigned p=0;p<64*64;++p)check(kernel::R32(0x80100000+p*4)==0xFF123456,"SDK clear/readback pixels");
        struct Vertex{float x,y,z,w;uint32_t color;};
        const Vertex vertices[]={{8,8,.5f,1,0xFFFF0000},{56,8,.5f,1,0xFFFF0000},{8,56,.5f,1,0xFFFF0000}};
        std::memcpy(memory.data()+0x3000,vertices,sizeof vertices);
        kernel::W32(0x80002004,0x3000);s.streams[0]={0x80002000,sizeof(Vertex)};s.vs_handle=0x44;
        s.simple[gpu::kMColorWriteEnable/4]=0x01010101;s.rs[gpu::kRsFillMode]=0x1B02;
        backend->Draw(s,5,0,3,nullptr);
        backend->Sync(0x80100000,64*64*4);
        auto inside=kernel::R32(0x80100000+(12*64+12)*4),outside=kernel::R32(0x80100000+(60*64+60)*4);
        std::printf("SDK GPU pixels: inside=%08X outside=%08X\n",inside,outside);
        check(inside==0xFFFF0000&&outside==0xFF123456,"SDK triangle pixels");
        std::vector<uint32_t> triangle_pixels(64*64);
        for(unsigned p=0;p<triangle_pixels.size();++p)triangle_pixels[p]=kernel::R32(0x80100000+p*4);
        // Submit a decoded DRAW_ARRAYS range above the original 16-bit limit.
        recorded::Collector commands;
        check(commands.emit(0,0x17fc,5,0),"recorded begin");
        check(commands.emit(0,0x1810,0x02011170,4),"recorded array");
        check(commands.emit(0,0x17fc,0,8),"recorded end");
        auto& draw=commands.draws[0];
        Vertex wide_vertices[3];std::memcpy(wide_vertices,vertices,sizeof vertices);
        for(auto& v:wide_vertices)v.color=0xFF00FF00;
        std::memcpy(memory.data()+0x3000+70000*sizeof(Vertex),wide_vertices,sizeof wide_vertices);
        backend->Clear(s,0,nullptr,gpu::kClearTarget,0xFF123456,1,0);
        check(backend->Draw32(s,draw.primitive,uint32_t(draw.indices.size()),draw.indices.data()),"SDK recorded wide draw");
        // Successful direct submission must already own uploaded input bytes.
        std::memset(memory.data()+0x3000+70000*sizeof(Vertex),0,sizeof wide_vertices);
        draw.indices.assign(3,0);
        backend->Sync(0x80100000,64*64*4);
        check(kernel::R32(0x80100000+(12*64+12)*4)==0xFF00FF00,"SDK wide draw and upload ownership pixels");
        check(kernel::R32(0x80100000+(60*64+60)*4)==0xFF123456,"SDK wide outside preservation");
        for(unsigned p=0;p<triangle_pixels.size();++p)
            check(kernel::R32(0x80100000+p*4)==(triangle_pixels[p]==0xFFFF0000?0xFF00FF00:triangle_pixels[p]),"SDK ordinary/wide full coverage");
        // Two queued textured draws must keep the upload that each observed.
        gpu::State textured=s;textured.vs_handle=0x144;
        struct TexVertex{float x,y,z,w;uint32_t color;float u,v;};
        textured.streams[0].stride=sizeof(TexVertex);textured.textures[0]=0x80004000;
        kernel::W32(0x80004000,0x40000);kernel::W32(0x80004004,0x200000);
        kernel::W32(0x8000400c,0x1220);kernel::W32(0x80004010,1|(1<<12));
        auto& stage=textured.tss[0];stage[gpu::kTssColorOp]=stage[gpu::kTssAlphaOp]=2;
        stage[gpu::kTssColorArg1]=stage[gpu::kTssAlphaArg1]=2;
        stage[gpu::kTssAddressU]=stage[gpu::kTssAddressV]=3;
        stage[gpu::kTssMinFilter]=stage[gpu::kTssMagFilter]=1;
        auto square=[&](float x,float y,uint32_t color,bool notify){
            for(unsigned y=0;y<2;++y)for(unsigned column=0;column<2;++column)kernel::W32(0x80200000+y*64+column*4,color);
            if(notify)gpu::MarkDirty(textured.textures[0]);
            const TexVertex v[]={{x,y,.5f,1,~0u,0,0},{x+20,y,.5f,1,~0u,1,0},{x,y+20,.5f,1,~0u,0,1},
                {x+20,y,.5f,1,~0u,1,0},{x+20,y+20,.5f,1,~0u,1,1},{x,y+20,.5f,1,~0u,0,1}};
            std::memcpy(memory.data()+0x3000,v,sizeof v);backend->Draw(textured,5,0,6,nullptr);
        };
        backend->Clear(s,0,nullptr,gpu::kClearTarget,0xFF123456,1,0);
        square(8,8,0xFF00FF00,false);square(36,8,0xFF0000FF,false);square(8,36,0xFFFF0000,true);
        backend->Sync(0x80100000,64*64*4);
        check(kernel::R32(0x80100000+(16*64+16)*4)==0xFF00FF00,"SDK first queued texture version");
        check(kernel::R32(0x80100000+(16*64+44)*4)==0xFF0000FF,"SDK mutated queued texture version");
        check(kernel::R32(0x80100000+(44*64+16)*4)==0xFFFF0000,"SDK explicit dirty epoch texture version");
        auto sampled_triangle=[&](float x,float u,float v){
            const TexVertex input[]={{x,8,.5f,1,~0u,u,v},{x+20,8,.5f,1,~0u,u,v},{x,28,.5f,1,~0u,u,v}};
            std::memcpy(memory.data()+0x3000,input,sizeof input);backend->Draw(textured,5,0,3,nullptr);
        };
        // A four-byte change outside every large-texture signature sample.
        kernel::W32(0x80004004,0x220000);kernel::W32(0x80004010,255|(255<<12)|(15u<<24));
        constexpr uint32_t large_bytes=256*256*4,changed=201*1024+73*4;
        for(unsigned i=0;i<64;++i){uint32_t begin=uint32_t(uint64_t(large_bytes-64)*i/63);check(changed+4<=begin||changed>=begin+64,"localized edit must miss sampled signature");}
        for(unsigned at=0;at<large_bytes;at+=4)kernel::W32(0x80220000+at,0xFF00FF00);
        backend->Clear(s,0,nullptr,gpu::kClearTarget,0xFF123456,1,0);
        sampled_triangle(8,73.5f,201.5f);kernel::W32(0x80220000+changed,0xFF0000FF);sampled_triangle(36,73.5f,201.5f);
        backend->Sync(0x80100000,64*64*4);
        check(kernel::R32(0x80100000+(12*64+12)*4)==0xFF00FF00,"SDK original large texture version");
        check(kernel::R32(0x80100000+(12*64+40)*4)==0xFF0000FF,"SDK localized large texture edit");
        // Same image bytes, changed P8 palette: both draws keep their version.
        kernel::W32(0x80004004,0x200000);kernel::W32(0x8000400c,0x01110B20);kernel::W32(0x80004010,0);
        kernel::W32(0x80200000,0x03030303);textured.palettes[0]=0x80006000;
        kernel::W32(0x80006000,0x30000);kernel::W32(0x80006004,0x270000);
        backend->Clear(s,0,nullptr,gpu::kClearTarget,0xFF123456,1,0);
        kernel::W32(0x8027000c,0xFF00FF00);sampled_triangle(8,.25f,.25f);
        kernel::W32(0x8027000c,0xFF0000FF);sampled_triangle(36,.25f,.25f);
        backend->Sync(0x80100000,64*64*4);
        check(kernel::R32(0x80100000+(12*64+12)*4)==0xFF00FF00,"SDK original P8 palette version");
        check(kernel::R32(0x80100000+(12*64+40)*4)==0xFF0000FF,"SDK edited P8 palette version");
        // Near/far ordering and an EQUAL pass through the actual depth buffer.
        s.zs={0x80005000,0x210000,0x2E20,s.rt.size};s.zscale=1;s.rs[gpu::kRsZEnable]=1;
        kernel::W32(s.zs.header,0x50000);kernel::W32(s.zs.header+4,s.zs.data);
        kernel::W32(s.zs.header+12,s.zs.format);kernel::W32(s.zs.header+16,s.zs.size);
        s.simple[gpu::kMZWriteEnable/4]=1;s.simple[gpu::kMZFunc/4]=0x201;
        backend->Clear(s,0,nullptr,gpu::kClearTarget|gpu::kClearZ,0xFF123456,1,0);
        auto depth_triangle=[&](float z,uint32_t color){
            Vertex v[3];std::memcpy(v,vertices,sizeof v);for(auto& a:v){a.z=z;a.color=color;}
            std::memcpy(memory.data()+0x3000,v,sizeof v);backend->Draw(s,5,0,3,nullptr);
        };
        depth_triangle(.25f,0xFF00FF00);depth_triangle(.75f,0xFF0000FF);
        backend->Sync(0x80100000,64*64*4);
        check(kernel::R32(0x80100000+(12*64+12)*4)==0xFF00FF00,"SDK LESS near/far ordering");
        s.simple[gpu::kMZFunc/4]=0x202;depth_triangle(.25f,0xFFFF0000);
        backend->Sync(0x80100000,64*64*4);
        check(kernel::R32(0x80100000+(12*64+12)*4)==0xFFFF0000,"SDK EQUAL depth ordering");
        backend->Flush();ImGui_ImplDX12_Shutdown();backend.reset();
        ImGui_ImplWin32_Shutdown();ImGui::DestroyContext();DestroyWindow(app::window);UnregisterClassW(wc.lpszClassName,wc.hInstance);CoUninitialize();
        std::puts("actual SDK D3D12 clear, wide/full-coverage triangles, queued geometry/textures, LESS/EQUAL depth and readback PASS");
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
