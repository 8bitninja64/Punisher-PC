// Bounded external function-entry trace; no target instruction or data writes.
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <io.h>
#include <fcntl.h>
struct Thread { HANDLE h; uint64_t teb; CONTEXT saved{}; bool configured=false; };
static_assert(sizeof(void*)==8,"call_watch requires Windows x64");
static HANDLE process;
static uint64_t base,slots[2],tls_index_rva,esp_offset,ebx_offset,guest_base;
static std::map<DWORD,Thread> threads;
static unsigned repairs;
template<class T> bool read(uint64_t a,T& v){SIZE_T n=0;return ReadProcessMemory(process,(void*)a,&v,sizeof v,&n)&&n==sizeof v;}
static SYMBOL_INFO symbol(const char* name){
    alignas(SYMBOL_INFO) char data[sizeof(SYMBOL_INFO)+1024]{};
    auto s=(SYMBOL_INFO*)data;s->SizeOfStruct=sizeof(SYMBOL_INFO);s->MaxNameLen=1024;
    if(!SymFromName(process,name,s))throw std::runtime_error(std::string("Missing symbol: ")+name);
    return *s;
}
static void configure(Thread& t,bool restore=false){
    CONTEXT c{};c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
    if(!GetThreadContext(t.h,&c))throw std::runtime_error("Get context failed");
    if(!t.configured){
        if(c.Dr7&255)throw std::runtime_error("Existing hardware breakpoint ownership");
        t.saved=c;t.configured=true;
    }
    if(restore){c=t.saved;}
    else {c.Dr0=slots[0];c.Dr1=slots[1];c.Dr6&=~3ull;c.Dr7=5;}
    if(!SetThreadContext(t.h,&c))throw std::runtime_error("Set debug context failed");
}
static void audit(bool stopped){
    for(auto& e:threads){auto& t=e.second;
        if(!stopped&&SuspendThread(t.h)==DWORD(-1))throw std::runtime_error("Suspend failed");
        try {CONTEXT c{};c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
            if(!GetThreadContext(t.h,&c))throw std::runtime_error("Audit context failed");
            if(c.Dr0!=slots[0]||c.Dr1!=slots[1]||(c.Dr7&0xffff00ffull)!=5){configure(t);++repairs;}
        }catch(...){if(!stopped)ResumeThread(t.h);throw;}
        if(!stopped&&ResumeThread(t.h)==DWORD(-1))throw std::runtime_error("Resume failed");
    }
}
static void capture(FILE* out,DWORD tid,CONTEXT& c){
    auto& t=threads.at(tid);uint32_t index=0,esp=0,ebx=0;uint64_t array=0,tls=0;
    if(!read(base+tls_index_rva,index)||index>4095||!read(t.teb+0x58,array)||!array||!read(array+8ull*index,tls)||!tls||
       !read(tls+esp_offset,esp)||!read(tls+ebx_offset,ebx))throw std::runtime_error("Guest TLS read failed");
    uint32_t stack[10]{},collision[16]{};
    bool stack_ok=esp&&read(guest_base+esp,stack);
    bool collision_ok=ebx&&read(guest_base+ebx,collision);
    LARGE_INTEGER q;QueryPerformanceCounter(&q);
    std::fprintf(out,"{\"kind\":\"entry\",\"qpc\":%lld,\"thread\":%lu,\"slot\":%u,\"rip\":%llu,\"esp\":%u,\"ebx\":%u,\"stack_ok\":%s,\"stack\":[",q.QuadPart,tid,(unsigned)((c.Dr6&1)?0:1),c.Rip,esp,ebx,stack_ok?"true":"false");
    for(int i=0;i<10;++i)std::fprintf(out,"%s%u",i?",":"",stack[i]);
    std::fprintf(out,"],\"collision_ok\":%s,\"collision\":[",collision_ok?"true":"false");
    for(int i=0;i<16;++i)std::fprintf(out,"%s%u",i?",":"",collision[i]);
    std::fprintf(out,"]}\n");std::fflush(out);
}
int main(int argc,char** argv){
    if(argc!=8){std::fprintf(stderr,"call_watch PID SECONDS EXE ENTRY1 ENTRY2 GUEST_BASE NEW_OUTPUT\n");return 2;}
    DWORD pid=strtoul(argv[1],nullptr,0);unsigned seconds=strtoul(argv[2],nullptr,0);
    guest_base=_strtoui64(argv[6],nullptr,0);if(!pid||!seconds||seconds>60)return 2;
    HANDLE file=CreateFileA(argv[7],GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return 2;
    int fd=_open_osfhandle((intptr_t)file,_O_WRONLY|_O_TEXT);
    if(fd<0){CloseHandle(file);return 2;}
    FILE* out=_fdopen(fd,"w");if(!out){_close(fd);return 2;}
    bool attached=false,pending=false,exited=false,failed=false,initial=true,symbols=false;unsigned hits=0;
    DEBUG_EVENT active{};DWORD status=DBG_CONTINUE;const char* reason="timeout";
    try {
        if(!DebugActiveProcess(pid))throw std::runtime_error("Attach failed");attached=true;
        if(!DebugSetProcessKillOnExit(FALSE))throw std::runtime_error("Kill-on-exit configuration failed");
        auto deadline=GetTickCount64()+1000ull*seconds;auto next=GetTickCount64()+250;
        while(GetTickCount64()<deadline&&hits<32&&!exited){
            DEBUG_EVENT e{};
            if(!WaitForDebugEvent(&e,100)){
                if(GetLastError()!=ERROR_SEM_TIMEOUT)throw std::runtime_error("Wait failed");
                if(process&&GetTickCount64()>=next){audit(false);next=GetTickCount64()+250;}continue;
            }
            active=e;pending=true;status=e.dwDebugEventCode==EXCEPTION_DEBUG_EVENT?DBG_EXCEPTION_NOT_HANDLED:DBG_CONTINUE;
            if(e.dwDebugEventCode==CREATE_PROCESS_DEBUG_EVENT){
                process=e.u.CreateProcessInfo.hProcess;
                threads[e.dwThreadId]={e.u.CreateProcessInfo.hThread,(uint64_t)e.u.CreateProcessInfo.lpThreadLocalBase};
                if(e.u.CreateProcessInfo.hFile)CloseHandle(e.u.CreateProcessInfo.hFile);
                char actual[32768],expected[32768];DWORD length=sizeof actual;
                if(!QueryFullProcessImageNameA(process,0,actual,&length)||!GetFullPathNameA(argv[3],sizeof expected,expected,nullptr)||_stricmp(actual,expected))
                    throw std::runtime_error("Target executable path mismatch");
                base=(uint64_t)e.u.CreateProcessInfo.lpBaseOfImage;
                SymSetOptions(SYMOPT_DEFERRED_LOADS|SYMOPT_FAIL_CRITICAL_ERRORS|SYMOPT_EXACT_SYMBOLS);
                if(!SymInitialize(process,nullptr,FALSE))throw std::runtime_error("Symbols initialization failed");symbols=true;
                if(!SymLoadModuleEx(process,nullptr,argv[3],nullptr,base,0,nullptr,0))throw std::runtime_error("Image symbols failed");
                slots[0]=symbol(argv[4]).Address;slots[1]=symbol(argv[5]).Address;
                auto a=symbol("g_esp"),b=symbol("g_ebx");
                if(!(a.Flags&SYMFLAG_TLSREL)||!(b.Flags&SYMFLAG_TLSREL)||a.Size!=4||b.Size!=4)throw std::runtime_error("Wrong TLS symbols");
                esp_offset=a.Address;ebx_offset=b.Address;tls_index_rva=symbol("_tls_index").Address-base;
                IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
                if(!read(base,dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<=0||dos.e_lfanew>1048576||
                   !read(base+dos.e_lfanew,nt)||nt.Signature!=IMAGE_NT_SIGNATURE||nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||
                   nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)throw std::runtime_error("Target is not a valid x64 image");
                for(auto address:slots)if(address<base||address-base>=nt.OptionalHeader.SizeOfImage)throw std::runtime_error("Entry outside image");
                if(esp_offset>1048572||ebx_offset>1048572||tls_index_rva>=nt.OptionalHeader.SizeOfImage-4)throw std::runtime_error("Symbol offsets out of bounds");
                configure(threads.at(e.dwThreadId));LARGE_INTEGER f;QueryPerformanceFrequency(&f);
                std::fprintf(out,"{\"kind\":\"attached\",\"frequency\":%lld,\"base\":%llu,\"entries\":[%llu,%llu]}\n",f.QuadPart,base,slots[0],slots[1]);std::fflush(out);
            }else if(e.dwDebugEventCode==CREATE_THREAD_DEBUG_EVENT){
                threads[e.dwThreadId]={e.u.CreateThread.hThread,(uint64_t)e.u.CreateThread.lpThreadLocalBase};configure(threads.at(e.dwThreadId));
            }else if(e.dwDebugEventCode==EXIT_THREAD_DEBUG_EVENT){auto it=threads.find(e.dwThreadId);if(it!=threads.end()){CloseHandle(it->second.h);threads.erase(it);}}
            else if(e.dwDebugEventCode==LOAD_DLL_DEBUG_EVENT){if(e.u.LoadDll.hFile)CloseHandle(e.u.LoadDll.hFile);}
            else if(e.dwDebugEventCode==EXIT_PROCESS_DEBUG_EVENT){exited=true;reason="target_exit";}
            else if(e.dwDebugEventCode==EXCEPTION_DEBUG_EVENT){
                if(e.u.Exception.ExceptionRecord.ExceptionCode==EXCEPTION_SINGLE_STEP){
                    CONTEXT c{};c.ContextFlags=CONTEXT_FULL|CONTEXT_DEBUG_REGISTERS;
                    if(!GetThreadContext(threads.at(e.dwThreadId).h,&c))throw std::runtime_error("Entry context failed");
                    if(c.Dr6&3){
                        if(c.Rip!=slots[0]&&c.Rip!=slots[1])throw std::runtime_error("Unexpected breakpoint location");
                        capture(out,e.dwThreadId,c);++hits;
                        status=(c.Dr6&(1ull<<14))?DBG_EXCEPTION_NOT_HANDLED:DBG_CONTINUE;
                        c.Dr6&=~3ull;c.EFlags|=0x10000; // resume past this execution breakpoint
                        if(!SetThreadContext(threads.at(e.dwThreadId).h,&c))throw std::runtime_error("Resume flag failed");
                    }
                }else if(e.u.Exception.ExceptionRecord.ExceptionCode==EXCEPTION_BREAKPOINT&&initial){initial=false;status=DBG_CONTINUE;}
            }
            if(hits==32){reason="event_limit";break;}
            if(!exited&&GetTickCount64()>=next){audit(true);next=GetTickCount64()+250;}
            if(!ContinueDebugEvent(e.dwProcessId,e.dwThreadId,status))throw std::runtime_error("Continue failed");pending=false;
        }
    }catch(const std::exception& e){failed=true;reason="error";std::fprintf(stderr,"%s error=%lu\n",e.what(),GetLastError());}
    if(attached&&!exited){
        for(auto& e:threads){auto& t=e.second;if(!t.configured)continue;
            bool suspended=!pending&&SuspendThread(t.h)!=DWORD(-1);
            if(!pending&&!suspended){failed=true;continue;}
            try{configure(t,true);}catch(...){failed=true;}
            if(suspended&&ResumeThread(t.h)==DWORD(-1))failed=true;
        }
        if(pending&&!ContinueDebugEvent(active.dwProcessId,active.dwThreadId,status))failed=true;
        if(!DebugActiveProcessStop(pid))failed=true;
    }
    if(symbols)SymCleanup(process);for(auto& e:threads)CloseHandle(e.second.h);if(process)CloseHandle(process);
    std::fprintf(out,"{\"kind\":\"finish\",\"reason\":\"%s\",\"hits\":%u,\"repairs\":%u,\"failed\":%s}\n",reason,hits,repairs,failed?"true":"false");fclose(out);
    return failed?1:0;
}
