#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <thread>
struct Renderer { void *private_view; };
static Renderer *renderer;
int main(int argc,char **argv){
    if(argc!=2)return 2;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    auto slot=static_cast<volatile uint32_t*>(VirtualAlloc(reinterpret_cast<void*>(0x20010000),4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,4096,nullptr);
    auto header=static_cast<volatile uint32_t*>(MapViewOfFileEx(mapping,FILE_MAP_ALL_ACCESS,0,0,4096,reinterpret_cast<void*>(0x80010000ull)));
    auto tiled=static_cast<volatile uint32_t*>(MapViewOfFileEx(mapping,FILE_MAP_ALL_ACCESS,0,0,4096,reinterpret_cast<void*>(0xf0010000ull)));
    void *private_view=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,4096);
    if(!slot||!header||!tiled||!private_view)return 2;
    Renderer state{private_view};renderer=&state;
    *header=6;
    std::printf("READY %lu %llx\n",GetCurrentProcessId(),reinterpret_cast<uint64_t>(&renderer)-reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr)));std::fflush(stdout);
    if(getchar()!='\n')return 2;
    *slot=0x80000000;
    Sleep(100);
    if(!std::strcmp(argv[1],"rearm")){
        HANDLE main_thread=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_SET_CONTEXT,FALSE,GetCurrentThreadId());
        std::thread clearer([=]{
            if(SuspendThread(main_thread)==DWORD(-1))ExitProcess(3);
            CONTEXT c{};c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
            if(!GetThreadContext(main_thread,&c))ExitProcess(3);
            c.Dr0=c.Dr1=c.Dr2=c.Dr3=c.Dr7=0;
            if(!SetThreadContext(main_thread,&c))ExitProcess(3);
            ResumeThread(main_thread);
        });clearer.join();CloseHandle(main_thread);
        Sleep(750);*header=0x12345678;
    }
    else if(!std::strcmp(argv[1],"breakpoint"))DebugBreak();
    else if(!std::strcmp(argv[1],"exception"))RaiseException(0xc0000005,EXCEPTION_NONCONTINUABLE,0,nullptr);
    else if(!std::strcmp(argv[1],"timeout"))Sleep(2500);
    else {
        volatile uint32_t *destination=!std::strcmp(argv[1],"primary")?header:!std::strcmp(argv[1],"tiled")?tiled:static_cast<volatile uint32_t*>(private_view);
        // A newly created writer must also receive the debugger's registers.
        std::thread writer([=]{*destination=0x12345678;});writer.join();
    }
    Sleep(100);
    UnmapViewOfFile(const_cast<uint32_t*>(header));UnmapViewOfFile(const_cast<uint32_t*>(tiled));UnmapViewOfFile(private_view);CloseHandle(mapping);
    return 0;
}
