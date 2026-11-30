/* Exercise the real crash writer with an isolated, caught guard-page fault. */
#include <windows.h>
#include <dbghelp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void probe_native_crash(EXCEPTION_POINTERS *exception);
static CONTEXT fault_context;
static void *fault_address;
static int captured;

static int capture(EXCEPTION_POINTERS *exception)
{
    if (exception->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION)
        return EXCEPTION_CONTINUE_SEARCH;
    fault_context = *exception->ContextRecord;
    fault_address = (void *)exception->ExceptionRecord->ExceptionInformation[1];
    captured = 1;
    probe_native_crash(exception);
    return EXCEPTION_EXECUTE_HANDLER;
}

static LONG WINAPI child_failure(EXCEPTION_POINTERS *exception)
{
    probe_native_crash(exception);
    return EXCEPTION_EXECUTE_HANDLER;
}

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main(int argc, char **argv)
{
    /* The launcher integration test starts this synthetic executable without
     * arguments. Exercise a real unhandled AV, with no interactive OS dialog. */
    if (argc == 1) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        SetUnhandledExceptionFilter(child_failure);
        void *guard = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_NOACCESS);
        CHECK(guard != NULL);
        *(volatile unsigned char *)guard = 7;
        return 2; /* unreachable */
    }
    CHECK(argc == 2);
    CHECK(_putenv_s("PUNISHER_CRASH_DUMP", argv[1]) == 0);
    void *guard = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_NOACCESS);
    CHECK(guard != NULL);
    unsigned char *marker = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(marker != NULL);
    for (unsigned i=0;i<4096;++i) marker[i]=(unsigned char)(i*37+11);
    __try { *(volatile unsigned char *)guard = 7; }
    __except(capture(GetExceptionInformation())) { }
    CHECK(captured && fault_address == guard);

    HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(file != INVALID_HANDLE_VALUE);
    LARGE_INTEGER size;
    CHECK(GetFileSizeEx(file, &size) && size.QuadPart > 0);
    HANDLE mapping = CreateFileMappingA(file, NULL, PAGE_READONLY, 0, 0, NULL);
    CHECK(mapping != NULL);
    unsigned char *base = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CHECK(base != NULL);
    MINIDUMP_DIRECTORY *directory;
    MINIDUMP_EXCEPTION_STREAM *exception;
    ULONG bytes;
    CHECK(MiniDumpReadDumpStream(base, ExceptionStream, &directory, (void **)&exception, &bytes));
    CHECK(bytes >= sizeof(*exception));
    CHECK(exception->ThreadId == GetCurrentThreadId());
    CHECK(exception->ExceptionRecord.ExceptionCode == EXCEPTION_ACCESS_VIOLATION);
    CHECK(exception->ExceptionRecord.ExceptionInformation[0] == 1);
    CHECK(exception->ExceptionRecord.ExceptionInformation[1] == (uintptr_t)guard);
    CHECK(exception->ExceptionRecord.ExceptionAddress == fault_context.Rip);
    CHECK(exception->ThreadContext.DataSize >= sizeof(CONTEXT));
    CHECK((uint64_t)exception->ThreadContext.Rva + sizeof(CONTEXT) <= (uint64_t)size.QuadPart);
    CONTEXT *saved = (CONTEXT *)(base + exception->ThreadContext.Rva);
    CHECK(saved->Rip == fault_context.Rip && saved->Rsp == fault_context.Rsp);
    CHECK(saved->Rax == fault_context.Rax && saved->Rcx == fault_context.Rcx);
    CHECK(saved->Rdx == fault_context.Rdx && saved->Rbx == fault_context.Rbx);
    CHECK(saved->Rsi == fault_context.Rsi && saved->Rdi == fault_context.Rdi);
    CHECK(saved->R8 == fault_context.R8 && saved->R9 == fault_context.R9);
    CHECK(saved->R10 == fault_context.R10 && saved->R11 == fault_context.R11);
    CHECK(saved->R12 == fault_context.R12 && saved->R13 == fault_context.R13);
    CHECK(saved->R14 == fault_context.R14 && saved->R15 == fault_context.R15);
    void *stream;
    CHECK(MiniDumpReadDumpStream(base, ThreadInfoListStream, &directory, &stream, &bytes));
    CHECK(MiniDumpReadDumpStream(base, ModuleListStream, &directory, &stream, &bytes));
    const char *full=getenv("PUNISHER_CRASH_FULL");
    if(full && full[0]=='1') {
        MINIDUMP_MEMORY64_LIST *memory;
        CHECK(MiniDumpReadDumpStream(base, Memory64ListStream, &directory, (void **)&memory, &bytes));
        uint64_t offset=memory->BaseRva;
        int found=0;
        for(uint64_t i=0;i<memory->NumberOfMemoryRanges;++i) {
            MINIDUMP_MEMORY_DESCRIPTOR64 *range=&memory->MemoryRanges[i];
            if((uintptr_t)marker>=range->StartOfMemoryRange &&
               (uintptr_t)marker+4096<=range->StartOfMemoryRange+range->DataSize) {
                uint64_t at=offset+(uintptr_t)marker-range->StartOfMemoryRange;
                CHECK(at+4096<=(uint64_t)size.QuadPart);
                CHECK(!memcmp(base+at,marker,4096));found=1;
            }
            offset+=range->DataSize;
        }
        CHECK(found);
    }
    UnmapViewOfFile(base); CloseHandle(mapping); CloseHandle(file);
    VirtualFree(guard, 0, MEM_RELEASE);
    VirtualFree(marker, 0, MEM_RELEASE);
    printf("PASS: actual access-violation dump preserves fault/thread/registers/modules (%lld bytes)\n", size.QuadPart);
    return 0;
}
