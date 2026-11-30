#pragma once
// Linux (DXVK-native): force-included into the D3D11 renderer's sources
// (src/renderer/*.cpp), so the same renderer source builds on both platforms.
// DXVK's windows.h supplies the types, COM and D3D/DXGI. The Win32 calls the
// renderer makes beyond Direct3D come from the framework's POSIX Win32 layer
// (external/xboxrecomp/src/platform/win32_compat.c), the implementation the
// rest of the Linux build uses; the base types have the same widths in both
// (DWORD/ULONG uint32_t, LONG int32_t, BOOL int, SIZE_T/HANDLE pointer-sized),
// and the structs below are copied from that layer's headers.
#ifndef _WIN32
#include <windows.h>
#include <immintrin.h>
#include <sched.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include <dlfcn.h>

#ifndef MAX_PATH
#define MAX_PATH 4096
#endif
#ifndef INFINITE
#define INFINITE 0xFFFFFFFFu
#endif
#ifndef INVALID_FILE_ATTRIBUTES
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu
#endif
#ifndef WAIT_OBJECT_0
#define WAIT_OBJECT_0 0u
#endif
#define PAGE_NOACCESS 0x01u
#define PAGE_READONLY 0x02u
#define PAGE_READWRITE 0x04u
#define MEM_COMMIT 0x1000u
#define MEM_RESERVE 0x2000u
#define MEM_RELEASE 0x8000u
#define FILE_MAP_ALL_ACCESS 0x000F001Fu
#define THREAD_PRIORITY_BELOW_NORMAL (-1)
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_HIGHEST 2
#define EXCEPTION_CONTINUE_SEARCH 0
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_EXECUTION (-1)
#define EXCEPTION_ACCESS_VIOLATION 0xC0000005u
#define EXCEPTION_MAXIMUM_PARAMETERS 15
#define GetFileExInfoStandard 0

#ifndef CALLBACK
#define CALLBACK
#endif
#define THREAD_QUERY_LIMITED_INFORMATION 0x0800u
#define MOVEFILE_REPLACE_EXISTING 0x1u
#define LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR 0x100u
#define LOAD_LIBRARY_SEARCH_DEFAULT_DIRS 0x1000u
typedef struct _FILETIME {
    DWORD dwLowDateTime;
    DWORD dwHighDateTime;
} FILETIME;
typedef unsigned long long ULONG64;
typedef union _ULARGE_INTEGER {
    struct { DWORD LowPart; DWORD HighPart; };
    ULONGLONG QuadPart;
} ULARGE_INTEGER;

typedef struct _MEMORY_BASIC_INFORMATION {
    PVOID BaseAddress;
    PVOID AllocationBase;
    DWORD AllocationProtect;
    SIZE_T RegionSize;
    DWORD State;
    DWORD Protect;
    DWORD Type;
} MEMORY_BASIC_INFORMATION, *PMEMORY_BASIC_INFORMATION;

#include "fault_record.h"
typedef PunisherFaultRecord EXCEPTION_RECORD, *PEXCEPTION_RECORD;
typedef PunisherFaultPointers EXCEPTION_POINTERS, *PEXCEPTION_POINTERS;
typedef PunisherFaultHandler PVECTORED_EXCEPTION_HANDLER;

#pragma pack(push, 2)
typedef struct tagBITMAPFILEHEADER {
    WORD bfType;
    DWORD bfSize;
    WORD bfReserved1;
    WORD bfReserved2;
    DWORD bfOffBits;
} BITMAPFILEHEADER;
#pragma pack(pop)
typedef struct tagBITMAPINFOHEADER {
    DWORD biSize;
    LONG biWidth;
    LONG biHeight;
    WORD biPlanes;
    WORD biBitCount;
    DWORD biCompression;
    DWORD biSizeImage;
    LONG biXPelsPerMeter;
    LONG biYPelsPerMeter;
    DWORD biClrUsed;
    DWORD biClrImportant;
} BITMAPINFOHEADER;

typedef struct _WIN32_FILE_ATTRIBUTE_DATA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;

extern "C" {
// The framework's POSIX Win32 layer.
BOOL CloseHandle(HANDLE h);
HANDLE CreateEventW(void *sa, BOOL manualReset, BOOL initialState, const wchar_t *name);
BOOL SetEvent(HANDLE h);
DWORD WaitForSingleObject(HANDLE h, DWORD ms);
DWORD WaitForMultipleObjects(DWORD count, const HANDLE *handles, BOOL waitAll, DWORD ms);
DWORD GetCurrentThreadId(void);
HANDLE GetCurrentThread(void);
DWORD GetCurrentProcessId(void);
DWORD GetFileAttributesA(const char *path);
BOOL SetThreadPriority(HANDLE h, int priority);
void SwitchToThread(void);
void Sleep(DWORD ms);
BOOL VirtualProtect(void *address, SIZE_T size, DWORD newProtect, DWORD *oldProtect);
SIZE_T VirtualQuery(const void *address, PMEMORY_BASIC_INFORMATION buffer, SIZE_T length);
ULONGLONG GetTickCount64(void);
BOOL QueryPerformanceCounter(LARGE_INTEGER *count);
BOOL QueryPerformanceFrequency(LARGE_INTEGER *freq);
void *MapViewOfFile(HANDLE mapping, DWORD access, DWORD offHigh, DWORD offLow, SIZE_T count);
void *MapViewOfFileEx(HANDLE mapping, DWORD access, DWORD offHigh, DWORD offLow, SIZE_T count, void *base);
HANDLE CreateFileMappingW(HANDLE file, void *sa, DWORD protect, DWORD sizeHigh, DWORD sizeLow, const wchar_t *name);
void *VirtualAlloc(void *address, SIZE_T size, DWORD type, DWORD protect);
BOOL VirtualFree(void *address, SIZE_T size, DWORD type);
DWORD GetLastError(void);
void SetLastError(DWORD error);
BOOL UnmapViewOfFile(const void *baseAddr);
BOOL CreateDirectoryA(const char *path, void *sa);
BOOL DeleteFileA(const char *path);
void ExitProcess(UINT exitCode);
}
// Vectored handlers for the renderer's page-protection faults: on Linux the
// host's SIGSEGV handler offers each fault to them (fault_record.h). Own name:
// the framework's AddVectoredExceptionHandler is a registration-only stub.
#define AddVectoredExceptionHandler punisher_add_fault_handler

// Small calls with no framework counterpart.
inline void YieldProcessor() { _mm_pause(); }
inline unsigned __popcnt(unsigned value) { return unsigned(__builtin_popcount(value)); }
inline int _putenv_s(const char *name, const char *value) { return setenv(name, value, 1); }
inline HRESULT SetThreadDescription(HANDLE, const wchar_t *) { return S_OK; }
inline DWORD GetThreadId(HANDLE) { return GetCurrentThreadId(); }
inline BOOL GetThreadTimes(HANDLE, FILETIME *, FILETIME *, FILETIME *, FILETIME *) { return FALSE; }
inline BOOL GetProcessTimes(HANDLE, FILETIME *, FILETIME *, FILETIME *, FILETIME *) { return FALSE; }
inline HANDLE GetCurrentProcess() { return reinterpret_cast<HANDLE>(intptr_t(-1)); }
// Only the opt-in render worker waits on addresses; its waits are 1 ms polls.
inline BOOL WaitOnAddress(volatile void *address, void *compare, SIZE_T size, DWORD) {
    if (!__builtin_memcmp(const_cast<void *>(address), compare, size)) sched_yield();
    return TRUE;
}
// Diagnostics only (CPU-cycle and RenderDoc captures): unavailable on Linux.
inline HANDLE OpenThread(DWORD, BOOL, DWORD) { return nullptr; }
inline BOOL QueryThreadCycleTime(HANDLE, ULONG64 *) { return FALSE; }
inline HMODULE LoadLibraryExA(const char *, HANDLE, DWORD) { return nullptr; }
inline HMODULE GetModuleHandleA(const char *) { return nullptr; }
inline void *GetProcAddress(HMODULE module, const char *name) { return module ? dlsym(module, name) : nullptr; }
inline DWORD GetModuleFileNameA(HMODULE, char *, DWORD) { return 0; }
inline BOOL GetFileAttributesExA(const char *, int, void *) { return FALSE; }
inline BOOL MoveFileExA(const char *from, const char *to, DWORD) { return rename(from, to) == 0; }
inline void WakeByAddressSingle(void *) {}
inline void WakeByAddressAll(void *) {}
#endif
