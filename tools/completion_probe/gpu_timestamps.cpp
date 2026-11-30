#include "../../src/renderer/gpu_timestamps.h"
#include <cstdlib>
#include <cstring>
using Microsoft::WRL::ComPtr;
static void need(bool ok){if(!ok){std::fputs("timestamp fixture failed\n",stderr);std::exit(1);}}
int main(int argc,char **argv){
 if(argc!=4)return 2;const bool overflow=!std::strcmp(argv[3],"overflow");
 if(!overflow&&std::strcmp(argv[3],"normal"))return 2;
 need(GpuTimestamps::valid({1000,FALSE},10,11));
 need(GpuTimestamps::valid({1000,FALSE},10,10));
 need(!GpuTimestamps::valid({1000,TRUE},10,11));
 need(!GpuTimestamps::valid({0,FALSE},10,11));
 need(!GpuTimestamps::valid({1000,FALSE},11,10));
 GpuTimestamps disabled;need(disabled.init(nullptr,nullptr,nullptr,nullptr));
 need(disabled.begin(0,3)&&disabled.end()&&disabled.boundary());
 ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> ctx;
 need(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&ctx)));
 GpuTimestamps stamps;need(stamps.init(device.Get(),ctx.Get(),argv[1],argv[2],overflow?2:8));
 need(stamps.boundary()); // Signal is created only after the armed no-op check.
 FILE *f=std::fopen(argv[2],"wx");need(f!=nullptr);need(std::fclose(f)==0);
 need(stamps.boundary());
 D3D11_TEXTURE2D_DESC d{};d.Width=512;d.Height=512;d.MipLevels=d.ArraySize=1;
 d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_RENDER_TARGET;
 ComPtr<ID3D11Texture2D> texture;ComPtr<ID3D11RenderTargetView> view;
 need(SUCCEEDED(device->CreateTexture2D(&d,nullptr,&texture)));
 need(SUCCEEDED(device->CreateRenderTargetView(texture.Get(),nullptr,&view)));
 for(unsigned i=0;i<4;++i){float color[4]={float(i)/4,0,0,1};need(stamps.begin(9,1));ctx->ClearRenderTargetView(view.Get(),color);need(stamps.end());}
 need(stamps.boundary());
 // Explicit harness completion only; the collector itself never flushes/waits.
 ctx->Flush();ULONGLONG start=GetTickCount64();
 while(!stamps.done()&&GetTickCount64()-start<5000){Sleep(5);need(stamps.boundary());}
 need(stamps.done());std::puts("timestamp fixture completed; inspect status/rows");return 0;
}
