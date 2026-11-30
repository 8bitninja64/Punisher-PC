/* Strict feasibility diagnostics. No unknown call is treated as success. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include "recomp_types.h"
#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>

extern ptrdiff_t xbox_GetMemoryOffset(void);

static void sample_feedback(void) {
    const uint8_t *mem = (const uint8_t *)xbox_GetMemoryOffset();
    __try {
        fprintf(stderr, "[PADWAIT] connected=%08X feedback statuses",
                *(const uint32_t *)(mem + 0xBA7CC4));
        for (unsigned i = 0; i < 4; ++i)
            fprintf(stderr, " %08X", *(const uint32_t *)(mem + 0x7CA648 + i * 0x46));
        fprintf(stderr, "\n");
    } __except(EXCEPTION_EXECUTE_HANDLER) { /* image may not be mapped yet */ }
}

static void sample_one(HANDLE thread, DWORD id) {
    CONTEXT ctx = {0};
    DWORD64 displacement = 0;
    DWORD line_displacement = 0;
    IMAGEHLP_LINE64 line = {0};
    char buffer[sizeof(SYMBOL_INFO) + 256] = {0};
    SYMBOL_INFO *symbol = (SYMBOL_INFO *)buffer;
    DWORD64 callers[24] = {0};
    unsigned depth = 0;
    ctx.ContextFlags = CONTEXT_FULL;
    if (SuspendThread(thread) == (DWORD)-1) return;
    BOOL valid = GetThreadContext(thread, &ctx);
    if (valid) {
        CONTEXT walk = ctx;
        __try {
            while (walk.Rip && depth < 24) {
                DWORD64 image_base = 0, frame = 0;
                PVOID handler_data = NULL;
                PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(walk.Rip, &image_base, NULL);
                callers[depth++] = walk.Rip;
                if (fn) RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, walk.Rip, fn,
                                        &walk, &handler_data, &frame, NULL);
                else { walk.Rip = *(DWORD64 *)walk.Rsp; walk.Rsp += 8; }
            }
        } __except(EXCEPTION_EXECUTE_HANDLER) { /* truncated sample */ }
    }
    ResumeThread(thread);
    if (!valid) return;
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 255;
    line.SizeOfStruct = sizeof(line);
    FILETIME created, exited, kernel_time, user_time;
    if (GetThreadTimes(thread, &created, &exited, &kernel_time, &user_time)) {
        ULARGE_INTEGER kernel, user;
        kernel.LowPart=kernel_time.dwLowDateTime;kernel.HighPart=kernel_time.dwHighDateTime;
        user.LowPart=user_time.dwLowDateTime;user.HighPart=user_time.dwHighDateTime;
        fprintf(stderr, "[THREAD CPU] thread=%lu kernel_ms=%.3f user_ms=%.3f\n", id,
                kernel.QuadPart/10000.0, user.QuadPart/10000.0);
    }
    fprintf(stderr, "[SAMPLE] thread=%lu native RIP=%llX", id, (unsigned long long)ctx.Rip);
    if (SymFromAddr(GetCurrentProcess(), ctx.Rip, &displacement, symbol))
        fprintf(stderr, " %s+%llX", symbol->Name, (unsigned long long)displacement);
    if (SymGetLineFromAddr64(GetCurrentProcess(), ctx.Rip, &line_displacement, &line))
        fprintf(stderr, " %s:%lu", line.FileName, line.LineNumber);
    fprintf(stderr, "\n");
    for (unsigned i = 1; i < depth; ++i) {
        if (SymFromAddr(GetCurrentProcess(), callers[i], &displacement, symbol) &&
            (strncmp(symbol->Name, "sub_", 4) == 0 ||
             strncmp(symbol->Name, "bridge_", 7) == 0 ||
             SymGetModuleBase64(GetCurrentProcess(), callers[i]) == (DWORD64)GetModuleHandle(NULL)))
            fprintf(stderr, "  [CALLER] %s+%llX\n", symbol->Name,
                    (unsigned long long)displacement);
    }
}

static DWORD WINAPI sample_thread(LPVOID ignored) {
    (void)ignored;
    int fast=getenv("PUNISHER_SAMPLE_FAST")!=NULL;
    DWORD busiest=0, ids[256]={0};uint64_t previous[256]={0};unsigned ticks=0, used=0;
    for (;;) {
        THREADENTRY32 entry = {0};
        Sleep(fast?200:10000);
        if(fast && ticks++%50 && busiest) {
            HANDLE thread=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,busiest);
            if(thread){sample_one(thread,busiest);CloseHandle(thread);}continue;
        }
        uint64_t largest_delta=0;DWORD next_busiest=0;
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot == INVALID_HANDLE_VALUE) continue;
        entry.dwSize = sizeof(entry);
        if (Thread32First(snapshot, &entry)) do {
            if (entry.th32OwnerProcessID == GetCurrentProcessId() &&
                entry.th32ThreadID != GetCurrentThreadId()) {
                HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT |
                                           THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID);
                if (thread) {
                    FILETIME created,exited,kernel_time,user_time;
                    if(GetThreadTimes(thread,&created,&exited,&kernel_time,&user_time)) {
                        ULARGE_INTEGER k,u;k.LowPart=kernel_time.dwLowDateTime;k.HighPart=kernel_time.dwHighDateTime;
                        u.LowPart=user_time.dwLowDateTime;u.HighPart=user_time.dwHighDateTime;
                        uint64_t total=k.QuadPart+u.QuadPart;unsigned at;
                        for(at=0;at<used && ids[at]!=entry.th32ThreadID;++at){}
                        if(at<256){if(at==used){ids[used++]=entry.th32ThreadID;previous[at]=total;}
                            uint64_t delta=total>=previous[at]?total-previous[at]:0;previous[at]=total;
                            if(delta>largest_delta){largest_delta=delta;next_busiest=entry.th32ThreadID;}}
                    }
                    sample_one(thread, entry.th32ThreadID); CloseHandle(thread);
                }
            }
        } while (Thread32Next(snapshot, &entry));
        CloseHandle(snapshot);
        busiest=next_busiest;
        sample_feedback();
        fflush(stderr);
    }
}

static LONG CALLBACK invalid_handle_trace(EXCEPTION_POINTERS *exception) {
    if (exception->ExceptionRecord->ExceptionCode != 0xC0000008u)
        return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT walk = *exception->ContextRecord;
    fprintf(stderr, "[INVALID_HANDLE] thread=%lu guest esp=%08X eax=%08X ecx=%08X edx=%08X\n",
            GetCurrentThreadId(), g_esp, g_eax, g_ecx, g_edx);
    __try {
        for (unsigned i = 0; i < 24 && walk.Rip; ++i) {
            char buffer[sizeof(SYMBOL_INFO) + 256] = {0};
            SYMBOL_INFO *symbol = (SYMBOL_INFO *)buffer;
            DWORD64 displacement = 0, image_base = 0, frame = 0;
            PVOID data = NULL;
            symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
            symbol->MaxNameLen = 255;
            fprintf(stderr, "  native %llX", (unsigned long long)walk.Rip);
            if (SymFromAddr(GetCurrentProcess(), walk.Rip, &displacement, symbol))
                fprintf(stderr, " %s+%llX", symbol->Name, (unsigned long long)displacement);
            fprintf(stderr, "\n");
            PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(walk.Rip, &image_base, NULL);
            if (fn) RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, walk.Rip, fn,
                                    &walk, &data, &frame, NULL);
            else { walk.Rip = *(DWORD64 *)walk.Rsp; walk.Rsp += 8; }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { /* retain partial trace */ }
    fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}

void probe_diagnostics_start(void) {
    AddVectoredExceptionHandler(1, invalid_handle_trace);
    if (!getenv("PUNISHER_SAMPLE")) return;
    HANDLE worker = CreateThread(NULL, 0, sample_thread, NULL, 0, NULL);
    if (worker) CloseHandle(worker);
}

extern ptrdiff_t xbox_GetMemoryOffset(void);

static void guest_context(void) {
    const uint8_t *base = (const uint8_t *)xbox_GetMemoryOffset();
    fprintf(stderr, "  guest esp=%08X eax=%08X ecx=%08X edx=%08X\n",
            g_esp, g_eax, g_ecx, g_edx);
    if (g_esp >= 0x01460000u && g_esp <= 0x0165FFC0u) {
        unsigned i;
        for (i = 0; i < 16; ++i)
            fprintf(stderr, "  stack %08X = %08X\n", g_esp + 4*i,
                    *(const uint32_t *)(base + g_esp + 4*i));
    }
}

typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup_manual(uint32_t address) {
    (void)address;
    return NULL;
}
void recomp_icall_fail_log(uint32_t address) {
    fprintf(stderr, "[STOP] unresolved indirect call 0x%08X\n", address);
    guest_context();
    fflush(stderr);
    exit(91);
}
void recomp_icall_not_code_log(uint32_t address) {
    fprintf(stderr, "[STOP] non-code indirect call 0x%08X\n", address);
    guest_context();
    fflush(stderr);
    exit(92);
}
void recomp_unimpl(const char *instruction, uint32_t address) {
    fprintf(stderr, "[STOP] unsupported instruction %s at 0x%08X\n", instruction, address);
    fflush(stderr);
    exit(93);
}
