// Process-only loopback using Microsoft's ApplicationLoopback activation pattern.
// Copyright (c) Microsoft Corporation. MIT; see LICENSE.microsoft.
// Project adaptation: bounded synchronous capture, 48 kHz PCM, explicit silence,
// packet diagnostics, create-new output, and no all-process capture mode.
#include <windows.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl.h>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <stdexcept>

using Microsoft::WRL::ComPtr;
static void check(HRESULT hr) {
    if (FAILED(hr)) { std::fprintf(stderr,"HRESULT 0x%08lx\n",(unsigned long)hr); throw std::runtime_error("Windows audio failure"); }
}
struct Handle {
    HANDLE value = nullptr;
    ~Handle() { if(value && value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
};
class Activation final : public Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
    Microsoft::WRL::FtmBase, IActivateAudioInterfaceCompletionHandler> {
public:
    Handle done;
    HRESULT status=E_PENDING;
    ComPtr<IAudioClient> client;
    Activation() { done.value=CreateEventW(nullptr,TRUE,FALSE,nullptr); }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* op) override {
        HRESULT result=E_UNEXPECTED;
        ComPtr<IUnknown> object;
        status=op->GetActivateResult(&result,&object);
        if(SUCCEEDED(status)) status=result;
        if(SUCCEEDED(status)) status=object.As(&client);
        SetEvent(done.value);
        return S_OK;
    }
};
static void write(HANDLE file,const void* data,DWORD size) {
    DWORD actual=0;
    if(!WriteFile(file,data,size,&actual,nullptr)||actual!=size) throw std::runtime_error("Incomplete WAV write");
}
static void header(HANDLE file,uint32_t bytes) {
    const uint32_t riff[]={0x46464952,36+bytes,0x45564157,0x20746d66,16};
    const WAVEFORMATEX format={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
    const uint32_t data[]={0x61746164,bytes};
    if(SetFilePointer(file,0,nullptr,FILE_BEGIN)==INVALID_SET_FILE_POINTER) throw std::runtime_error("WAV seek failed");
    write(file,riff,sizeof riff); write(file,&format,16); write(file,data,sizeof data);
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=4) { std::fprintf(stderr,"Usage: process_audio_capture PID SECONDS OUTPUT.wav (target process only)\n"); return 2; }
    wchar_t* end=nullptr;
    auto pid=wcstoul(argv[1],&end,10);
    if(!pid||*end) return 2;
    auto seconds=wcstoul(argv[2],&end,10);
    if(seconds<1||seconds>90||*end) return 2;
    try {
        check(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        auto handler=Microsoft::WRL::Make<Activation>();
        if(!handler||!handler->done.value) throw std::runtime_error("Event creation failed");
        AUDIOCLIENT_ACTIVATION_PARAMS params{};
        params.ActivationType=AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        params.ProcessLoopbackParams.TargetProcessId=pid;
        params.ProcessLoopbackParams.ProcessLoopbackMode=PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        PROPVARIANT property{};
        property.vt=VT_BLOB; property.blob.cbSize=sizeof params;
        property.blob.pBlobData=reinterpret_cast<BYTE*>(&params);
        ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
        check(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,__uuidof(IAudioClient),&property,handler.Get(),&operation));
        if(WaitForSingleObject(handler->done.value,10000)!=WAIT_OBJECT_0) throw std::runtime_error("Activation timeout");
        check(handler->status);
        WAVEFORMATEX format={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
        auto client=handler->client;
        check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK|
              AUDCLNT_STREAMFLAGS_EVENTCALLBACK|AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,0,0,&format,nullptr));
        Handle ready; ready.value=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!ready.value) throw std::runtime_error("Capture event creation failed");
        check(client->SetEventHandle(ready.value));
        ComPtr<IAudioCaptureClient> capture;
        check(client->GetService(IID_PPV_ARGS(&capture)));
        Handle file; file.value=CreateFileW(argv[3],GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file.value==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot create new output file");
        header(file.value,0);
        check(client->Start());
        std::puts("READY 48000 S16LE 2 include-target-tree"); std::fflush(stdout);
        auto started=GetTickCount64();
        uint32_t total=0, packets=0, discontinuities=0, time_errors=0, silent=0;
        uint64_t first_position=0,last_position=0;
        std::vector<BYTE> zeros;
        while(GetTickCount64()-started<seconds*1000ull) {
            auto wait=WaitForSingleObject(ready.value,1000);
            if(wait==WAIT_FAILED) throw std::runtime_error("Capture wait failed");
            UINT32 available=0;
            check(capture->GetNextPacketSize(&available));
            while(available) {
                BYTE* data=nullptr; UINT32 frames=0; DWORD flags=0; UINT64 pos=0,qpc=0;
                check(capture->GetBuffer(&data,&frames,&flags,&pos,&qpc));
                DWORD bytes=frames*4;
                if(!packets) first_position=pos;
                last_position=pos+frames;
                discontinuities+=(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)!=0;
                time_errors+=(flags&AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)!=0;
                if(flags&AUDCLNT_BUFFERFLAGS_SILENT) { zeros.assign(bytes,0); data=zeros.data(); silent+=frames; }
                write(file.value,data,bytes);
                check(capture->ReleaseBuffer(frames));
                total+=bytes; ++packets;
                check(capture->GetNextPacketSize(&available));
            }
        }
        check(client->Stop()); header(file.value,total);
        if(!FlushFileBuffers(file.value)) throw std::runtime_error("WAV flush failed");
        std::printf("{\"frames\":%u,\"packets\":%u,\"discontinuities\":%u,\"timestamp_errors\":%u,\"silent_frames\":%u,\"first_position\":%llu,\"last_position\":%llu}\n",
            total/4,packets,discontinuities,time_errors,silent,first_position,last_position);
        return total ? 0 : 1;
    } catch(const std::exception& error) { std::fprintf(stderr,"%s\n",error.what()); return 1; }
}
