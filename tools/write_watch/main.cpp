// Bounded external data-breakpoint diagnosis. No target instructions are patched.
// Watches a guest pointer slot plus its contiguous/tiled/private physical aliases.
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstdint>
#include <map>
#include <stdexcept>

static HANDLE process;
static uint64_t image_base;
static std::map<DWORD,HANDLE> threads;
static uint64_t slots[4]{};
static uint64_t pointer_slot,guest_base,renderer_rva,private_offset;
static uint32_t expected,pointee,previous;
static bool saw_expected;
static unsigned repairs;

template<class T> static bool read(uint64_t address,T &out) {
    SIZE_T got=0;
    return ReadProcessMemory(process,reinterpret_cast<void*>(address),&out,sizeof out,&got)&&got==sizeof out;
}
static void configure(HANDLE thread,bool clear=false) {
    CONTEXT c{};c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
    if(!GetThreadContext(thread,&c))throw std::runtime_error("GetThreadContext failed");
    c.Dr0=clear?0:slots[0];c.Dr1=clear?0:slots[1];c.Dr2=clear?0:slots[2];c.Dr3=clear?0:slots[3];
    c.Dr6&=~15ull;c.Dr7=0; // Preserve an independent trap-flag single step.
    if(!clear)for(unsigned i=0;i<4;++i)if(slots[i])c.Dr7|=(1ull<<(i*2))|(13ull<<(16+i*4)); // local, write, 4 bytes
    if(!SetThreadContext(thread,&c))throw std::runtime_error("SetThreadContext failed");
}
static bool refresh() {
    uint32_t pointer=0;
    if(!read(pointer_slot,pointer)||!pointer||(pointer&3))return false;
    uint64_t next[4]={pointer_slot,guest_base+pointer,0,0};
    if(pointer>=0x80000000u&&pointer<0x84000000u){
        next[2]=guest_base+0xf0000000ull+(pointer-0x80000000u);
        uint64_t renderer=0,private_memory=0;
        if(renderer_rva&&read(image_base+renderer_rva,renderer)&&renderer&&read(renderer+private_offset,private_memory))
            next[3]=private_memory?private_memory+(pointer-0x80000000u):0;
    }
    bool changed=false;
    for(unsigned i=0;i<4;++i){changed|=next[i]!=slots[i];slots[i]=next[i];}
    if(pointer!=pointee){pointee=pointer;saw_expected=false;previous=0;}
    uint32_t word=0;
    if(read(slots[1],word)){previous=word;saw_expected|=word==expected;}
    if(changed)std::printf("ARM pointer=%08x slots=%llx,%llx,%llx,%llx word=%08x expected_seen=%u\n",pointee,slots[0],slots[1],slots[2],slots[3],previous,saw_expected);
    return changed;
}
static void audit(bool stopped) {
    // Publication may occur while a restored thread context has cleared its
    // debug registers, or via a kernel copy. Discover it without guessing an
    // allocation address. A damaged first observation never counts as a hit.
    refresh();
    for(auto &entry:threads){
        if(!stopped&&SuspendThread(entry.second)==DWORD(-1))throw std::runtime_error("Audit suspend failed");
        try {
            CONTEXT c{};c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
            if(!GetThreadContext(entry.second,&c))throw std::runtime_error("Audit context failed");
            uint64_t dr7=0;for(unsigned i=0;i<4;++i)if(slots[i])dr7|=(1ull<<(i*2))|(13ull<<(16+i*4));
            if(c.Dr0!=slots[0]||c.Dr1!=slots[1]||c.Dr2!=slots[2]||c.Dr3!=slots[3]||(c.Dr7&0xffff00ffull)!=dr7){
                std::printf("REARM thread=%lu old=%llx,%llx,%llx,%llx dr7=%llx\n",entry.first,c.Dr0,c.Dr1,c.Dr2,c.Dr3,c.Dr7);
                configure(entry.second);++repairs;
            }
        } catch(...){if(!stopped)ResumeThread(entry.second);throw;}
        if(!stopped&&ResumeThread(entry.second)==DWORD(-1))throw std::runtime_error("Audit resume failed");
    }
    if(repairs>128)throw std::runtime_error("Rearm bound reached");
    std::fflush(stdout);
}
static void evidence(const DEBUG_EVENT &event,HANDLE file) {
    CONTEXT context{};context.ContextFlags=CONTEXT_ALL;
    if(!GetThreadContext(threads.at(event.dwThreadId),&context))throw std::runtime_error("Fault context failed");
    std::printf("WRITE thread=%lu rip=%llx rax=%llx rcx=%llx rdx=%llx rbx=%llx rsp=%llx rbp=%llx rsi=%llx rdi=%llx r8=%llx r9=%llx r10=%llx r11=%llx r12=%llx r13=%llx r14=%llx r15=%llx\n",
        event.dwThreadId,context.Rip,context.Rax,context.Rcx,context.Rdx,context.Rbx,context.Rsp,context.Rbp,context.Rsi,context.Rdi,context.R8,context.R9,context.R10,context.R11,context.R12,context.R13,context.R14,context.R15);
    uint64_t stack[32]{};
    if(read(context.Rsp,stack)){for(unsigned i=0;i<32;++i)std::printf("STACK %u %llx\n",i*8,stack[i]);}
    EXCEPTION_RECORD record=event.u.Exception.ExceptionRecord;
    EXCEPTION_POINTERS pointers{&record,&context};
    MINIDUMP_EXCEPTION_INFORMATION exception{event.dwThreadId,&pointers,FALSE};
    BOOL okay=MiniDumpWriteDump(process,event.dwProcessId,file,
        static_cast<MINIDUMP_TYPE>(MiniDumpWithFullMemory|MiniDumpWithThreadInfo),&exception,nullptr,nullptr);
    std::printf("DUMP complete=%u error=%lu\n",okay,okay?0:GetLastError());std::fflush(stdout);
    if(!okay)throw std::runtime_error("External dump failed");
}
int wmain(int argc,wchar_t **argv) {
    if(argc!=9){std::fprintf(stderr,"Usage: write_watch PID POINTER_SLOT GUEST_BASE RENDERER_RVA PRIVATE_OFFSET EXPECTED_WORD SECONDS NEW_DUMP\n");return 2;}
    DWORD pid=wcstoul(argv[1],nullptr,0);
    pointer_slot=_wcstoui64(argv[2],nullptr,0);guest_base=_wcstoui64(argv[3],nullptr,0);
    renderer_rva=_wcstoui64(argv[4],nullptr,0);private_offset=_wcstoui64(argv[5],nullptr,0);
    expected=wcstoul(argv[6],nullptr,0);unsigned seconds=wcstoul(argv[7],nullptr,0);
    if(!pid||!pointer_slot||(pointer_slot&3)||!seconds||seconds>180)return 2;
    HANDLE output=CreateFileW(argv[8],GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(output==INVALID_HANDLE_VALUE)return 2;
    slots[0]=pointer_slot;bool attached=false,hit=false,exited=false;unsigned writes=0;
    DEBUG_EVENT active{};bool pending=false,attach_breakpoint=true,failed=false;
    DWORD pending_status=DBG_CONTINUE;
    try {
        if(!DebugActiveProcess(pid))throw std::runtime_error("DebugActiveProcess failed");
        attached=true;
        if(!DebugSetProcessKillOnExit(FALSE))throw std::runtime_error("DebugSetProcessKillOnExit failed");
        auto deadline=GetTickCount64()+seconds*1000ull;
        auto next_audit=GetTickCount64()+250;
        while(GetTickCount64()<deadline&&!hit&&!exited){
            DEBUG_EVENT event{};
            if(!WaitForDebugEvent(&event,100)){
                if(GetLastError()!=ERROR_SEM_TIMEOUT)throw std::runtime_error("WaitForDebugEvent failed");
                if(GetTickCount64()>=next_audit){audit(false);next_audit=GetTickCount64()+250;}
                continue;
            }
            active=event;pending=true;
            pending_status=event.dwDebugEventCode==EXCEPTION_DEBUG_EVENT?DBG_EXCEPTION_NOT_HANDLED:DBG_CONTINUE;
            if(event.dwDebugEventCode==CREATE_PROCESS_DEBUG_EVENT){
                process=event.u.CreateProcessInfo.hProcess;image_base=reinterpret_cast<uint64_t>(event.u.CreateProcessInfo.lpBaseOfImage);
                threads[event.dwThreadId]=event.u.CreateProcessInfo.hThread;
                if(event.u.CreateProcessInfo.hFile)CloseHandle(event.u.CreateProcessInfo.hFile);
                refresh();configure(threads.at(event.dwThreadId));
                std::printf("ATTACHED pid=%lu image=%llx\n",pid,image_base);
            } else if(event.dwDebugEventCode==CREATE_THREAD_DEBUG_EVENT){
                threads[event.dwThreadId]=event.u.CreateThread.hThread;configure(event.u.CreateThread.hThread);
            } else if(event.dwDebugEventCode==EXIT_THREAD_DEBUG_EVENT){
                auto found=threads.find(event.dwThreadId);if(found!=threads.end()){CloseHandle(found->second);threads.erase(found);}
            } else if(event.dwDebugEventCode==LOAD_DLL_DEBUG_EVENT){
                if(event.u.LoadDll.hFile)CloseHandle(event.u.LoadDll.hFile);
            } else if(event.dwDebugEventCode==EXIT_PROCESS_DEBUG_EVENT){
                std::printf("TARGET EXIT %lu\n",event.u.ExitProcess.dwExitCode);exited=true;
            } else if(event.dwDebugEventCode==EXCEPTION_DEBUG_EVENT){
                DWORD code=event.u.Exception.ExceptionRecord.ExceptionCode;
                if(code==EXCEPTION_SINGLE_STEP){
                    CONTEXT c{};c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
                    if(!GetThreadContext(threads.at(event.dwThreadId),&c))throw std::runtime_error("Debug status failed");
                    if(c.Dr6&15){
                        pending_status=(c.Dr6&(1ull<<14))?DBG_EXCEPTION_NOT_HANDLED:DBG_CONTINUE;
                        uint32_t word=0;read(slots[1],word);++writes;
                        std::printf("CHANGE thread=%lu slots=%llx old=%08x new=%08x valid_seen=%u\n",event.dwThreadId,c.Dr6&15,previous,word,saw_expected);
                        hit=(c.Dr6&14)&&saw_expected&&word!=expected;
                        if(hit)evidence(event,output);
                        previous=word;saw_expected|=word==expected;
                        refresh();for(auto &entry:threads)configure(entry.second);
                        if(writes>=128&&!hit)throw std::runtime_error("Write event bound reached");
                    }
                } else if(code==EXCEPTION_BREAKPOINT&&attach_breakpoint){
                    attach_breakpoint=false;pending_status=DBG_CONTINUE;
                }
            }
            std::fflush(stdout);
            if(hit)break; // detach with all thread breakpoints cleared while stopped
            if(!exited&&GetTickCount64()>=next_audit){audit(true);next_audit=GetTickCount64()+250;}
            if(!ContinueDebugEvent(event.dwProcessId,event.dwThreadId,pending_status))throw std::runtime_error("ContinueDebugEvent failed");
            pending=false;
        }
    } catch(const std::exception &error){failed=true;std::fprintf(stderr,"%s (Windows error %lu)\n",error.what(),GetLastError());}
    if(attached&&!exited){
        // If no debug event holds the process, explicitly suspend each thread
        // before clearing our registers. Resume only suspensions we added.
        for(auto &entry:threads){
            bool suspended=!pending&&SuspendThread(entry.second)!=DWORD(-1);
            if(!pending&&!suspended){failed=true;std::fprintf(stderr,"Cannot suspend thread %lu for cleanup\n",entry.first);continue;}
            try{configure(entry.second,true);}catch(const std::exception &error){failed=true;std::fprintf(stderr,"Cleanup thread %lu: %s\n",entry.first,error.what());}
            if(suspended&&ResumeThread(entry.second)==DWORD(-1)){failed=true;std::fprintf(stderr,"Cannot resume thread %lu\n",entry.first);}
        }
        if(pending&&!ContinueDebugEvent(active.dwProcessId,active.dwThreadId,pending_status)){failed=true;std::fprintf(stderr,"Cannot continue pending event\n");}
        if(!DebugActiveProcessStop(pid)){failed=true;std::fprintf(stderr,"Cannot detach debugger (Windows error %lu)\n",GetLastError());}
    }
    for(auto &entry:threads)CloseHandle(entry.second);
    if(process)CloseHandle(process);CloseHandle(output);
    std::printf("FINISH hit=%u writes=%u repairs=%u exited=%u failed=%u\n",hit,writes,repairs,exited,failed);return hit&&!failed?0:1;
}
