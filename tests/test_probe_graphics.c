#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

void nv2a_pb_set_subchannel_handler(int (*fn)(uint32_t,uint32_t,uint32_t)) { (void)fn; }
void nv2a_pb_exec_finish(void) {}
void nv2a_pb_exec_flush(void) {}
int probe_renderer_prepare_copy(unsigned a,unsigned b,unsigned c,unsigned d){return 0;}
void probe_renderer_note_write(unsigned a,unsigned b){}
static void (*shutdown_hook)(void);
void punisher_pfb_service_shutdown(void) {}
void probe_pfb_set_shutdown(void (*fn)(void)){shutdown_hook=fn;}
static uint8_t *memory;
static uint32_t (*resolve)(void);
static int (*software_method)(uint32_t);
static uint32_t signaled;
static uint32_t fixup;
void probe_apply_gpu_fixups(uint32_t record) { fixup = record; }
void nv2a_pb_set_software_method_handler(int (*fn)(uint32_t)) { software_method = fn; }
int xbox_SignalGuestEvent(uint32_t va) { signaled = va; return 1; }
ptrdiff_t xbox_GetMemoryOffset(void) { return (ptrdiff_t)memory; }
void nv2a_pb_set_semaphore_resolver(uint32_t (*fn)(void)) { resolve = fn; }
/* Async semaphore releases: registration, and the drain that must precede
 * every software method (a method-5 waiter re-reads the semaphore). */
static int (*publisher)(uint32_t,uint32_t);
static void (*idle_hook)(void);
static unsigned drains, drains_before_signal;
int probe_renderer_take_release(unsigned va,unsigned value){(void)va;(void)value;return 0;}
static unsigned idle_calls;
void probe_renderer_idle(void){++idle_calls;}
void probe_renderer_drain_releases(void){++drains;if(!signaled)++drains_before_signal;}
void nv2a_pb_set_semaphore_publisher(int (*fn)(uint32_t,uint32_t)) { publisher = fn; }
void nv2a_pb_set_idle_hook(void (*fn)(void)) { idle_hook = fn; }
static int (*event_signal)(unsigned);
static int defer_result;
static unsigned deferred_event;
void probe_renderer_set_event_signal(int (*fn)(unsigned)) { event_signal = fn; }
int probe_renderer_defer_event(unsigned event) { if (defer_result) deferred_event = event; return defer_result; }
static unsigned polls;
void probe_renderer_poll_releases(void){++polls;}
static int fence_mode;
int (*g_fb_gpu_frame)(uint32_t, uint32_t, uint32_t, uint32_t, void **);
int probe_renderer_gpu_frame(unsigned a, unsigned b, unsigned c, unsigned d, void **h) { (void)a; (void)b; (void)c; (void)d; (void)h; return 0; }
int probe_renderer_async_fence(void) { return fence_mode; }
extern void probe_graphics_init(void);

static int query_readable(uintptr_t address) {
    MEMORY_BASIC_INFORMATION info;
    return VirtualQuery((void *)address,&info,sizeof info) && info.State==MEM_COMMIT && !(info.Protect&(PAGE_NOACCESS|PAGE_GUARD));
}
static uint32_t reference_resolve(void) {
    uintptr_t base=(uintptr_t)memory;uint32_t device,target;
    if(!query_readable(base+0x32E928u))return 0;
    device=*(volatile uint32_t *)(base+0x32E928u);
    if(!device||device>0xFFFFFFCBu||!query_readable(base+device+0x30u))return 0;
    target=*(volatile uint32_t *)(base+device+0x30u);
    if((target&3u)||target<0x80000000u||target>=0x84000000u||!query_readable(base+target))return 0;
    return target;
}
static int reference_event(void) {
    uintptr_t base=(uintptr_t)memory;uint32_t device,event;
    if(!query_readable(base+0x32E928u))return 0;
    device=*(volatile uint32_t *)(base+0x32E928u);
    if(device<0x10000u||device>0x03FFE220u)return 0;
    event=device+0x1DCCu;
    if(!query_readable(base+event)||!query_readable(base+event+15))return 0;
    return xbox_SignalGuestEvent(event);
}
int main(int argc,char **argv) {
    int failed = 0;
    memory = VirtualAlloc(NULL, (SIZE_T)0x84000000u, MEM_RESERVE, PAGE_READWRITE);
    if (!memory) return 2;
    probe_graphics_init();
    if(shutdown_hook!=punisher_pfb_service_shutdown)return 90;
    if (!resolve || resolve() != 0) return 3;
    if (!VirtualAlloc(memory + 0x32E000u, 4096, MEM_COMMIT, PAGE_READWRITE) ||
        !VirtualAlloc(memory + 0x32C000u, 4096, MEM_COMMIT, PAGE_READWRITE) ||
        !VirtualAlloc(memory + 0x330000u, 8192, MEM_COMMIT, PAGE_READWRITE) ||
        !VirtualAlloc(memory + 0x80001000u, 4096, MEM_COMMIT, PAGE_READWRITE)) return 4;
    if (resolve() != 0) failed++;
    *(uint32_t *)(memory + 0x32E928u) = 0x330000u;
    *(uint32_t *)(memory + 0x330030u) = 0x80001000u;
    if (resolve() != 0x80001000u) failed++;
    if(argc==2&&!strcmp(argv[1],"--benchmark")) {
        LARGE_INTEGER frequency,begin,end;volatile uint32_t check=0;
        QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&begin);
        for(unsigned i=0;i<200000;++i)check^=reference_resolve();
        QueryPerformanceCounter(&end);double reference=(double)(end.QuadPart-begin.QuadPart)/frequency.QuadPart;
        QueryPerformanceCounter(&begin);
        for(unsigned i=0;i<200000;++i)check^=resolve();
        QueryPerformanceCounter(&end);double guarded=(double)(end.QuadPart-begin.QuadPart)/frequency.QuadPart;
        QueryPerformanceCounter(&begin);
        for(unsigned i=0;i<200000;++i)check^=reference_event();
        QueryPerformanceCounter(&end);double event_reference=(double)(end.QuadPart-begin.QuadPart)/frequency.QuadPart;
        QueryPerformanceCounter(&begin);
        for(unsigned i=0;i<200000;++i)check^=software_method(5);
        QueryPerformanceCounter(&end);double event_guarded=(double)(end.QuadPart-begin.QuadPart)/frequency.QuadPart;
        printf("200k event callbacks query %.6f s guarded %.6f s checksum %08X\n",event_reference,event_guarded,(unsigned)check);
        signaled=0;
        printf("200k semaphore resolves query %.6f s guarded %.6f s checksum %08X\n",reference,guarded,(unsigned)check);
    }
    if (publisher != probe_renderer_take_release || !idle_hook) failed++;
    idle_calls = 0; idle_hook();
    if (idle_calls != 1) { printf("idle hook did not reach the renderer\n"); failed++; }
    if (g_fb_gpu_frame != probe_renderer_gpu_frame) failed++;
    signaled = 0; drains = drains_before_signal = 0;
    if (software_method(1) || signaled) failed++;
    if (!software_method(5) || signaled != 0x331DCCu) failed++;
    if (drains != 2 || drains_before_signal != 2) { printf("drain order: %u/%u\n", drains_before_signal, drains); failed++; }
    /* Deferred fence: the validated event is queued, not signalled or drained now. */
    if ((void *)event_signal != (void *)xbox_SignalGuestEvent) failed++;
    signaled = 0; drains = 0; defer_result = 1; deferred_event = 0;
    if (!software_method(5) || signaled || drains || deferred_event != 0x331DCCu) { printf("deferred fence\n"); failed++; }
    defer_result = 0;
    /* Under the fence option NOP and unimplemented methods are not ordering
     * points; without it they drain. */
    fence_mode = 1; drains = 0; polls = 0;
    if (software_method(0) || software_method(1) || drains || polls != 2) { printf("fence-mode nop drained or did not poll\n"); failed++; }
    fence_mode = 0;
    if (software_method(0) || drains != 1) { printf("reference nop did not drain\n"); failed++; }
    drains = 0;
    *(uint32_t *)(memory + 0x32C4D0u) = 2;
    if (!software_method((7u << 5) | 13u) || fixup != 0x32C770u ||
        *(uint32_t *)(memory + 0x32C4D0u) != 1) failed++;
    *(uint32_t *)(memory + 0x330030u) = 0x80001001u;
    if (resolve() != 0) failed++;
    *(uint32_t *)(memory + 0x330030u) = 0x80002000u;
    if (resolve() != 0) failed++;
    *(uint32_t *)(memory + 0x330030u) = 0x330000u;
    if (resolve() != 0) failed++;
    *(uint32_t *)(memory + 0x32E928u) = 0xFFFFFFF0u;
    if (resolve() != 0) failed++;
    signaled = 0;
    if (software_method(5) || signaled) failed++;
    /* No cached pointer/readability assumption survives a switch or unmap. */
    *(uint32_t *)(memory + 0x32E928u) = 0x330000u;
    if(!VirtualAlloc(memory+0x80003000u,4096,MEM_COMMIT,PAGE_READWRITE))return 5;
    *(uint32_t *)(memory+0x330030u)=0x80003000u;
    if(resolve()!=0x80003000u)failed++;
    VirtualFree(memory+0x80001000u,4096,MEM_DECOMMIT);
    if(resolve()!=0x80003000u)failed++;
    DWORD protection;
    VirtualProtect(memory+0x80003000u,4096,PAGE_NOACCESS,&protection);
    if(resolve()!=0)failed++;
    VirtualProtect(memory+0x80003000u,4096,PAGE_READWRITE,&protection);
    if(resolve()!=0x80003000u)failed++;
    VirtualProtect(memory+0x80003000u,4096,PAGE_READWRITE|PAGE_GUARD,&protection);
    if(resolve()!=0)failed++;
    MEMORY_BASIC_INFORMATION guard_info;
    VirtualQuery(memory+0x80003000u,&guard_info,sizeof guard_info);
    if(!(guard_info.Protect&PAGE_GUARD))failed++;
    VirtualProtect(memory+0x80003000u,4096,PAGE_READWRITE,&protection);
    VirtualFree(memory+0x80003000u,4096,MEM_DECOMMIT);
    if(resolve()!=0)failed++;
    VirtualProtect(memory+0x32E000u,4096,PAGE_NOACCESS,&protection);
    if(resolve()!=0)failed++;
    VirtualProtect(memory+0x32E000u,4096,PAGE_READWRITE,&protection);
    *(uint32_t *)(memory+0x32E928u)=0x340000u; /* reserved but uncommitted device */
    if(resolve()!=0)failed++;
    /* Event records can cross a page: all bytes must be accessible, and a
     * rejected record must not signal or consume a guard flag. */
    *(uint32_t *)(memory+0x32E928u)=0x33022Cu; /* event at 0x331FF8 */
    signaled=0;
    if(software_method(5)||signaled)failed++;
    if(!VirtualAlloc(memory+0x332000u,4096,MEM_COMMIT,PAGE_READWRITE))return 6;
    if(!software_method(5)||signaled!=0x331FF8u)failed++;
    signaled=0;
    VirtualProtect(memory+0x332000u,4096,PAGE_READWRITE|PAGE_GUARD,&protection);
    if(software_method(5)||signaled)failed++;
    VirtualQuery(memory+0x332000u,&guard_info,sizeof guard_info);
    if(!(guard_info.Protect&PAGE_GUARD))failed++;
    VirtualProtect(memory+0x332000u,4096,PAGE_NOACCESS,&protection);
    if(software_method(5)||signaled)failed++;
    VirtualProtect(memory+0x332000u,4096,PAGE_READWRITE,&protection);
    if(!software_method(5)||signaled!=0x331FF8u)failed++;
    VirtualFree(memory+0x332000u,4096,MEM_DECOMMIT);signaled=0;
    if(software_method(5)||signaled)failed++;
    VirtualFree(memory, 0, MEM_RELEASE);
    if (failed) fprintf(stderr, "%d semaphore resolver checks failed\n", failed);
    return failed != 0;
}

/* Optional PFB diagnostic linkage; these fixtures do not enable it. */
void xbox_SetPfbObserver(void (*observer)(unsigned,unsigned)) {(void)observer;}
void probe_pfb_observe(unsigned kind,unsigned value) {(void)kind;(void)value;}
