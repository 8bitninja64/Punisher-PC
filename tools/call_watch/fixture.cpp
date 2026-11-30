#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <thread>
extern "C" { __declspec(thread) uint32_t g_esp,g_ebx; }
__declspec(noinline) void fixture_entry_a(){volatile int x=1;(void)x;}
__declspec(noinline) void fixture_entry_b(){volatile int x=2;(void)x;}
static void fire(uint32_t marker){
 // Use a fixed low address for a synthetic guest stack, unique per worker.
 auto memory=(uint32_t*)VirtualAlloc((void*)(uintptr_t)(0x20000000+marker*0x10000),4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
 if(!memory)ExitProcess(3);
 memory[0]=marker;memory[1]=0x12345678;memory[11]=0xcafe0000+marker;
 g_esp=(uint32_t)(uintptr_t)memory;g_ebx=g_esp;
 fixture_entry_a();fixture_entry_b();VirtualFree(memory,0,MEM_RELEASE);
}
int main(int argc,char** argv){
 SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
 std::printf("READY %lu\n",GetCurrentProcessId());std::fflush(stdout);
 if(getchar()!='\n')return 2;
 if(argc>1&&argv[1][0]=='t'){fire(1);return 0;}
 if(argc>1&&argv[1][0]=='b'){DebugBreak();return 4;}
 if(argc>1&&argv[1][0]=='l'){for(int i=0;i<40;++i)fire(1);return 0;}
 if(argc>1&&argv[1][0]=='e'){RaiseException(0xc0000005,EXCEPTION_NONCONTINUABLE,0,nullptr);return 4;}
 fire(1);std::thread t([]{fire(2);});t.join();Sleep(500);return 0;
}
