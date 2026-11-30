/* Opt-in, bounded observation around original generated audio calls.
   --exclude-manual uses supported _gen wrappers; no title instruction is replaced. */
#include "recomp_types.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

extern void sub_00298BCC_gen(void);
extern void sub_002988E1_gen(void);
extern void sub_0029A1E2_gen(void);
extern void sub_0029A635_gen(void);

static INIT_ONCE init_once = INIT_ONCE_STATIC_INIT;
static char capture_directory[768];
static volatile LONG event_count;
static volatile LONG current_descriptor;
static BOOL CALLBACK initialize(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    DWORD n = GetEnvironmentVariableA("PUNISHER_AUDIO_CAPTURE", capture_directory, sizeof(capture_directory));
    if (!n || n >= sizeof(capture_directory)) capture_directory[0] = 0;
    return TRUE;
}
static int enabled(void)
{
    InitOnceExecuteOnce(&init_once, initialize, NULL, NULL);
    return capture_directory[0] != 0;
}
static int copy_guest(void *destination, uint32_t address, size_t length)
{
    /* Capturing must not invoke an MMIO handler or consume a guarded-page event. */
    if (!address || address >= 0xfd000000u || length > UINT32_MAX - address) return 0;
    uintptr_t cursor = (uintptr_t)g_xbox_mem_offset + address;
    if (length > UINTPTR_MAX - cursor) return 0;
    uintptr_t end = cursor + length;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION region;
        if (!VirtualQuery((const void *)cursor, &region, sizeof(region)) || region.State != MEM_COMMIT ||
            (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(region.Protect &
            (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return 0;
        uintptr_t next = (uintptr_t)region.BaseAddress + region.RegionSize;
        if (next <= cursor) return 0;
        cursor = next < end ? next : end;
    }
    __try { memcpy(destination, (const void *)(g_xbox_mem_offset + (uintptr_t)address), length); }
    __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static void write_bytes(LONG id, const char *tag, const void *data, size_t bytes)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%03ld_%s.bin", capture_directory, id, tag);
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "[AUDIOCAP] create failed event=%ld tag=%s error=%lu\n", id, tag, GetLastError()); return;
    }
    DWORD written = 0;
    if (!WriteFile(file, data, (DWORD)bytes, &written, NULL) || written != bytes)
        fprintf(stderr, "[AUDIOCAP] short write event=%ld tag=%s\n", id, tag);
    CloseHandle(file);
}
static void write_guest(LONG id, const char *tag, uint32_t address, uint32_t bytes)
{
    if (!bytes || bytes > 65536) return;
    void *buffer = malloc(bytes);
    if (buffer && copy_guest(buffer, address, bytes)) write_bytes(id, tag, buffer, bytes);
    else fprintf(stderr, "[AUDIOCAP] unreadable event=%ld tag=%s address=%08X bytes=%u\n", id, tag, address, bytes);
    free(buffer);
}
typedef struct Capture {
    uint32_t magic, version, kind, thread, guest_stack, result, arg_count, args[6];
} Capture;
static LONG begin(Capture *record, uint32_t kind, unsigned argc)
{
    if (!enabled()) return 0;
    LONG id = InterlockedIncrement(&event_count);
    if (id > 96) return 0;
    memset(record, 0, sizeof(*record));
    record->magic = 0x50414341; record->version = 1; record->kind = kind;
    record->thread = GetCurrentThreadId(); record->guest_stack = g_esp; record->arg_count = argc;
    if (g_esp > UINT32_MAX - 4 || !copy_guest(record->args, g_esp + 4, argc * 4)) return 0;
    return id;
}
static void finish(LONG id, Capture *record)
{
    record->result = g_eax;
    write_bytes(id, "record", record, sizeof(*record));
    fprintf(stderr, "[AUDIOCAP] event=%ld kind=%u result=%08X\n", id, record->kind, record->result);
}
static void write_descriptor(LONG id, uint32_t descriptor)
{
    uint32_t count = 0;
    if (!copy_guest(&count, descriptor, 4) || count > 64) return;
    write_guest(id, "descriptor", descriptor, 8 + count * 32);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t state[2]; char tag[32];
        if (descriptor > UINT32_MAX - (8 + i * 32 + 8)) break;
        if (copy_guest(state, descriptor + 8 + i * 32 + 8, sizeof(state))) {
            /* Real descriptors point into GP MMIO. Retain metadata only there;
               the entry observer below captures the actual transfer payload. */
            if (state[0] >= 0xfd000000u) continue;
            snprintf(tag, sizeof(tag), "state_%u", i);
            write_guest(id, tag, state[0], state[1]);
        }
    }
}

void sub_00298BCC(void)
{
    Capture record;
    LONG id = begin(&record, 1, 4);
    if (id) {
        InterlockedExchange(&current_descriptor, 0);
        write_guest(id, "location", record.args[1], 8);
    }
    sub_00298BCC_gen();
    if (id) {
        finish(id, &record);
        uint32_t descriptor = 0;
        if ((int32_t)g_eax >= 0 && copy_guest(&descriptor, record.args[3], 4)) {
            InterlockedExchange(&current_descriptor, (LONG)descriptor);
            write_descriptor(id, descriptor);
        }
    }
}
void sub_002988E1(void)
{
    Capture record;
    LONG id = begin(&record, 2, 6);
    if (id) write_guest(id, "effect_data", record.args[3], record.args[4]);
    sub_002988E1_gen();
    if (id) finish(id, &record);
}
void sub_0029A1E2(void)
{
    Capture record;
    LONG id = begin(&record, 3, 3);
    if (id) write_guest(id, "listener", record.args[1], 48);
    sub_0029A1E2_gen();
    if (id) {
        finish(id, &record);
        if ((int32_t)g_eax >= 0) write_descriptor(id, (uint32_t)InterlockedCompareExchange(&current_descriptor, 0, 0));
    }
}

void sub_0029B351_enter(void)
{
    /* Original thiscall: five stack arguments (effect, offset, data, size,
       flags). This entry observer makes no claim about the eventual result. */
    Capture record;
    LONG id = begin(&record, 4, 5);
    if (id) {
        write_guest(id, "transfer", record.args[2], record.args[3]);
        record.result = 0xfffffffeu; /* entry-only record, no returned HRESULT */
        write_bytes(id, "record", &record, sizeof(record));
    }
}

void sub_0029A635(void)
{
    Capture record;LONG id=begin(&record,5,2);
    if(id)write_guest(id,"wave_format",record.args[1],18);
    sub_0029A635_gen();
    if(id){write_guest(id,"normalized_format",record.args[0],12);finish(id,&record);}
}

void sub_002971D7_enter(void)
{
    Capture record;LONG id=begin(&record,6,5);
    if(id){
        write_guest(id,"caller",g_esp,4);
        write_guest(id,"pcm_0",record.args[1],record.args[2]);
        write_guest(id,"pcm_1",record.args[3],record.args[4]);
        record.result=0xfffffffeu;write_bytes(id,"record",&record,sizeof(record));
    }
}

/* Supported generated entry hook, observation only. Guest instructions remain
 * generated and unchanged; timestamp precedes the request store by its prologue. */
void sub_00323100_enter(void) {
    /* XDK D3D's kick sites (KickOff 0x00322F6C, 0x0032301B) call this right
     * before writing DMA_PUT: the RunPushBuffer fixup throttle runs there. */
    {
        uint32_t ret = MEM32(g_esp);
        if (ret == 0x00322F6Cu || ret == 0x0032301Bu) {
            extern void probe_fixup_throttle(void);
            probe_fixup_throttle();
        }
    }
    extern void probe_pfb_request(void);
    probe_pfb_request();
    extern void punisher_pfb_service_request(void);
    punisher_pfb_service_request();
}

/* PUNISHER_NATIVE_MATMUL (sub_002921A6) and the unlock_all hook
 * (sub_00194970_enter) are shared with the Linux host
 * (platform/linux/manual_hooks_posix.c). */
#include "patches/shared_hooks.inc"
