#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>

/* Native registers distinguish translated guest pointer faults from host TLS
 * or context corruption. Optional dumps stay in the requested private path. */
void probe_native_crash(EXCEPTION_POINTERS *ep) {
    const CONTEXT *c = ep->ContextRecord;
    fprintf(stderr, "[NATIVE CRASH] thread=%lu rax=%llX rcx=%llX rdx=%llX rbx=%llX rsp=%llX rbp=%llX\n",
            GetCurrentThreadId(), c->Rax, c->Rcx, c->Rdx, c->Rbx, c->Rsp, c->Rbp);
    fprintf(stderr, "[NATIVE CRASH] rsi=%llX rdi=%llX r8=%llX r9=%llX r10=%llX r11=%llX r12=%llX r13=%llX r14=%llX r15=%llX\n",
            c->Rsi, c->Rdi, c->R8, c->R9, c->R10, c->R11, c->R12, c->R13, c->R14, c->R15);
    const char *path = getenv("PUNISHER_CRASH_DUMP");
    if (path && *path) {
        HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION exception = {GetCurrentThreadId(), ep, FALSE};
            const char *full = getenv("PUNISHER_CRASH_FULL");
            MINIDUMP_TYPE type = MiniDumpWithThreadInfo;
            if (full && full[0] == '1') type |= MiniDumpWithFullMemory;
            BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
                type, &exception, NULL, NULL);
            fprintf(stderr, "[NATIVE CRASH] minidump %s: %s (error %lu)\n", path, ok ? "written" : "failed", ok ? 0 : GetLastError());
            CloseHandle(file);
        } else fprintf(stderr, "[NATIVE CRASH] cannot create dump: %lu\n", GetLastError());
    }
    fflush(stderr);
}
