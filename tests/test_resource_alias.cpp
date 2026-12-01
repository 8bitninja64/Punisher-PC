#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <atomic>
#include <chrono>
#include "resource_alias.h"
#include "d3d11_renderer.h"
#include "submission_workload.h"
#include "host_protection.h"
extern "C" {
#include "nv2a_backend.h"
}
static uintptr_t offset;
static HANDLE mapping;
static void (*host_access)(void *,size_t);
static void (*host_io)(void *,size_t,int);
extern "C" void xbox_SetContiguousHostIo(void (*observer)(void *,size_t,int)){host_io=observer;}
extern "C" void xbox_SetContiguousHostAccess(void (*observer)(void *,size_t)){host_access=observer;}
extern "C" void xbox_ContiguousHostAccess(void *p,size_t bytes){if(host_access)host_access(p,bytes);}
extern "C" void xbox_ContiguousHostIo(void *p,size_t bytes,int event){if(host_io)host_io(p,bytes,event);else if(event==1&&host_access)host_access(p,bytes);}
extern "C" HANDLE xbox_QueryContiguousAliases(void **a,void **b,size_t *bytes){*a=reinterpret_cast<void*>(offset+0x80000000ull);*b=reinterpret_cast<void*>(offset+0xF0000000ull);*bytes=0x4000000;return mapping;}
static const Nv2aBackend *backend;
static void (*sync_gpu)();
extern "C" ptrdiff_t xbox_GetMemoryOffset(){return ptrdiff_t(offset);}
extern "C" void xbox_FramebufferWindowStart(){}
extern "C" void nv2a_backend_register_with_present_sync(const Nv2aBackend *b,void(*s)()){backend=b;sync_gpu=s;}
extern "C" void nv2a_backend_register_execution_callbacks(void(*)(),void(*)(),uint32_t(*)(int)){}
extern "C" void nv2a_backend_register_fixed_callback(int(*)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*),uint32_t){}
extern "C" void nv2a_backend_register_fixed_shared(int){}
extern "C" void nv2a_fixed_retain(void*){}
extern "C" void nv2a_fixed_release(void*){}
extern "C" void nv2a_backend_register_program_callback(int(*)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*)){}
extern "C" void nv2a_backend_register_compact_program_callback(int(*)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*)){}
extern "C" int nv2a_backend_decode_texture(const Nv2aTexture *t,uint32_t *out){
 for(unsigned i=0;i<t->width*t->height;++i)out[i]=t->color==0xB?reinterpret_cast<uint32_t*>(offset+t->palette)[reinterpret_cast<uint8_t*>(offset+t->offset)[i]]:reinterpret_cast<uint32_t*>(offset+t->offset)[i];return 1;
}
#ifdef _WIN32
static bool delayed_fault(void *address) {
 __try {ULONG_PTR args[]={0,reinterpret_cast<ULONG_PTR>(address)};RaiseException(EXCEPTION_ACCESS_VIOLATION,0,2,args);return true;}
 __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#else
// Linux: the same read access-violation record, handed to the renderer's
// vectored handlers directly (what RaiseException does on Windows), and a
// SIGSEGV handler that offers real faults to them, as the game host does.
#include <signal.h>
#include <ucontext.h>
static bool delayed_fault(void *address) {return punisher_linux_offer_fault(address,0)!=0;}
static void segv(int,siginfo_t *info,void *context) {
 const ucontext_t *uc=static_cast<const ucontext_t*>(context);
 if(punisher_linux_offer_fault(info->si_addr,(uc->uc_mcontext.gregs[REG_ERR]&2)!=0))return;
 signal(SIGSEGV,SIG_DFL);
}
static const bool segv_installed=[]{struct sigaction sa{};sa.sa_sigaction=segv;sa.sa_flags=SA_SIGINFO|SA_NODEFER;sigaction(SIGSEGV,&sa,nullptr);return true;}();
// Kernel I/O into guest memory through a pipe, as the Windows test does with
// CreatePipe: read()/write() report EFAULT for a protected page instead of
// faulting, like Windows kernel I/O. File descriptors stand in for handles.
#include <unistd.h>
static BOOL CreatePipe(HANDLE *read_end,HANDLE *write_end,void *,DWORD) {
 int fds[2];if(pipe(fds))return FALSE;
 *read_end=reinterpret_cast<HANDLE>(intptr_t(fds[0])+1);*write_end=reinterpret_cast<HANDLE>(intptr_t(fds[1])+1);return TRUE;
}
static int pipe_fd(HANDLE h) {return int(reinterpret_cast<intptr_t>(h)-1);}
static BOOL ReadFile(HANDLE h,void *buffer,DWORD bytes,DWORD *done,void *) {
 ssize_t n=read(pipe_fd(h),buffer,bytes);*done=n>0?DWORD(n):0;return n>=0;
}
static BOOL WriteFile(HANDLE h,const void *buffer,DWORD bytes,DWORD *done,void *) {
 ssize_t n=write(pipe_fd(h),buffer,bytes);*done=n>0?DWORD(n):0;return n>=0;
}
static void close_pipe(HANDLE h) {close(pipe_fd(h));}
#define CLOSE_PIPE(h) close_pipe(h)
#endif
#ifdef _WIN32
#define CLOSE_PIPE(h) CloseHandle(h)
#endif
static int failures;
// Deferred fence signal: records the semaphore word seen when it fires.
static uint32_t fence_sem_seen,fence_signals;
static int fence_signal(unsigned event){fence_sem_seen=*reinterpret_cast<uint32_t*>(offset+0x800A0040);++fence_signals;return event==0x80331DCC;}
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);++failures;}}while(0)
int main(int argc,char **argv) {
 const bool completion_benchmark=argc>1&&!std::strncmp(argv[1],"--completion",12);
 const bool completion_reference=completion_benchmark&&!std::strcmp(argv[1],"--completion-reference");
 const bool texture_watch=argc>1&&!std::strcmp(argv[1],"--texture");
 const bool protection_leases=std::getenv("PUNISHER_PROTECTION_LEASES")!=nullptr;
 const bool async_releases=argc>1&&!std::strcmp(argv[1],"--async-releases");
 const bool queued_test=async_releases||(argc>1&&!std::strcmp(argv[1],"--queued-completion"));
 if(async_releases){_putenv_s("PUNISHER_ASYNC_SEMAPHORE","1");_putenv_s("PUNISHER_ASYNC_FENCE","1");probe_renderer_set_event_signal(fence_signal);}
 const bool queued_submission=argc>2&&!std::strcmp(argv[1],"--queued-submission");
 const bool queue_enabled=std::getenv("PUNISHER_QUEUED_COMPLETION")!=nullptr;
 if(texture_watch)_putenv_s("PUNISHER_TEXTURE_WRITE_TRACKING","1");
 const bool deferred=texture_watch||completion_benchmark||queued_test||queued_submission||(argc>1&&!std::strcmp(argv[1],"--deferred"));
 if(completion_reference)_putenv_s("PUNISHER_COMPLETION_REFERENCE","1");
 const bool reference=argc>1&&!deferred;
 using namespace resource_alias;
 CHECK(may_overlap(contiguous(0x80001000,4096),contiguous(0xF0001000,1)));
 CHECK(!may_overlap(contiguous(0x80001000,4096),contiguous(0xF0002000,1)));
 CHECK(may_overlap(contiguous(0x1000,4096),contiguous(0x80001000,1))); // unknown != disproved
 CHECK(!contiguous(0x83FFFFFF,2).known);CHECK(!contiguous(0xFFFFFFFF,2).known);
 CHECK(!contiguous(0x80000000,0).known);
 // Two actual section views with the same virtual spacing as the pinned runtime.
 // Reserve first to find a free span, then fail cleanly if either view cannot map.
 void *span=VirtualAlloc(nullptr,0x74000000ull,MEM_RESERVE,PAGE_NOACCESS);
 if(!span)return 2;
 uintptr_t first=reinterpret_cast<uintptr_t>(span);VirtualFree(span,0,MEM_RELEASE);
 HANDLE section=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,0x4000000,nullptr);
 if(!section)return 2;
 void *physical=MapViewOfFileEx(section,FILE_MAP_ALL_ACCESS,0,0,0x4000000,reinterpret_cast<void*>(first));
 void *tiled=MapViewOfFileEx(section,FILE_MAP_ALL_ACCESS,0,0,0x4000000,reinterpret_cast<void*>(first+0x70000000));
 if(!physical||!tiled){if(physical)UnmapViewOfFile(physical);if(tiled)UnmapViewOfFile(tiled);CloseHandle(section);return 2;}
 mapping=section;offset=first-0x80000000ull;
 auto word=[&](uint32_t va)->uint32_t& {return *reinterpret_cast<uint32_t*>(offset+va);};
 word(0x80010000)=0xFF123456;CHECK(word(0xF0010000)==0xFF123456);
 _putenv_s("PUNISHER_RENDERER","d3d11");_putenv_s("PUNISHER_RANGE_COPY","1");
 if(deferred)_putenv_s("PUNISHER_DEFERRED_READBACK","1");probe_renderer_init();
 if(host_io)host_io(reinterpret_cast<void*>(offset+0x80220000),16,1);
 Nv2aSurface a{};a.color_va=0xF0010000;a.width=a.height=a.clear_width=a.clear_height=16;
 a.pitch=64;a.bytes_per_pixel=4;a.aa_sx=a.aa_sy=1;a.format=0x28;
 Nv2aSurface b=a;b.color_va=0x80020000;
 Nv2aRenderState r{};r.color_mask=0x01010101;r.blend_src=1;r.blend_eq=0x8006;r.depth_func=0x201;
 if(queued_test||queued_submission) {
  Nv2aSurface surface=a;surface.color_va=0x80050000;surface.width=surface.height=surface.clear_width=surface.clear_height=64;surface.pitch=256;
  backend->clear(&surface,&r,0xF0,0xFF000000,0);sync_gpu();CHECK(word(surface.color_va)==0xFF000000);
  if(queued_submission) {
   Nv2aVertex v[3]{};v[0].x=8;v[0].y=8;v[1].x=56;v[1].y=8;v[2].x=8;v[2].y=56;
   for(auto &vertex:v){vertex.rhw=1;vertex.z=100;vertex.u=vertex.v=.5f;for(auto &c:vertex.color0)c=1;}
   Nv2aTexture tex{};tex.offset=0x80200000;tex.width=tex.height=128;tex.pitch=512;tex.color=0x12;tex.valid=1;tex.addr_u=tex.addr_v=3;tex.levels=1;
   for(unsigned i=0;i<16384;++i)word(tex.offset+4*i)=0xFF40A0C0;
   Nv2aBatch batch{};batch.vertices=v;batch.count=3;batch.state=&r;batch.texture=&tex;
   unsigned completions=0;
   submission_workload(queue_enabled?"d3d11_queued":"d3d11_deferred",argv[2],
    [&]{backend->clear(&surface,&r,0xF0,0xFF102030,0);},
    [&](unsigned blend){r.blend_enable=blend;backend->draw(&surface,&batch);},
    [&]{unsigned long long ticket=0;if(queue_enabled){ticket=probe_renderer_enqueue_completion();CHECK(ticket!=0);}else sync_gpu();
      if(++completions%32==0){if(ticket)probe_renderer_wait_completion(ticket);
       CHECK(word(surface.color_va+12*256+48)==0xFF40A0C0);}},
    [&]{return reinterpret_cast<const uint8_t*>(offset+surface.color_va);});
  } else if(async_releases) {
   // Guest semaphore word outside every target. Values must appear strictly in
   // order and never ahead of a completed ticket (each take queues one).
   const uint32_t sem=0x800A0000;word(sem)=0;uint32_t seen=0;
   for(uint32_t i=1;i<=300;++i) {
    backend->clear(&surface,&r,0xF0,0xFF000000+i,0);
    CHECK(probe_renderer_take_release(sem,i)==1);
    uint32_t v=word(sem);CHECK(v>=seen&&v<i+1);seen=v;
   }
   probe_renderer_drain_releases();CHECK(word(sem)==300);
   CHECK(word(0xF0050000)==0xFF00012C);
   // A deferred fence signal sits between two releases: it must see the
   // earlier value written and the later one not yet written.
   const uint32_t sem2=0x800A0040;word(sem2)=0;
   for(uint32_t i=1;i<=40;++i) {
    backend->clear(&surface,&r,0xF0,0xFF000000+i,0);CHECK(probe_renderer_take_release(sem2,2*i-1)==1);
    CHECK(probe_renderer_defer_event(0x80331DCC)==1);
    backend->clear(&surface,&r,0xF0,0xFF000000+i,0);CHECK(probe_renderer_take_release(sem2,2*i)==1);
    probe_renderer_drain_releases();
    CHECK(fence_signals==i&&fence_sem_seen==2*i-1&&word(sem2)==2*i);
   }
   // Idle publication: the device poller alone must complete a pending value.
   backend->clear(&surface,&r,0xF0,0xFF0000AA,0);CHECK(probe_renderer_take_release(sem,301)==1);
   ULONGLONG begin=GetTickCount64();
   while(word(sem)!=301&&GetTickCount64()-begin<10000)probe_renderer_idle();
   CHECK(word(sem)==301);
   // An unprotected dirty target forces the synchronous path; every earlier
   // value is published before the caller writes the new one.
   backend->clear(&surface,&r,0xF0,0xFF0000BB,0);CHECK(probe_renderer_take_release(sem,302)==1);
   Nv2aSurface small=a;small.color_va=0x80090000;backend->clear(&small,&r,0xF0,0xFF445566,0);
   CHECK(probe_renderer_take_release(sem,303)==0);CHECK(word(sem)==302);
   sync_gpu();word(sem)=303;CHECK(word(small.color_va)==0xFF445566);
   // Shutdown publishes what is still pending.
   backend->clear(&surface,&r,0xF0,0xFF0000CC,0);CHECK(probe_renderer_take_release(sem,304)==1);
   probe_renderer_shutdown();CHECK(word(sem)==304);CHECK(word(surface.color_va)==0xFF0000CC);
  } else {
   // Without PUNISHER_ASYNC_SEMAPHORE the publisher is inert.
   CHECK(probe_renderer_take_release(0x800A0000,1)==0);probe_renderer_idle();probe_renderer_drain_releases();
   CHECK(probe_renderer_defer_event(0x80331DCC)==0);
   unsigned long long last=0,observed=0;
   // More than the queue's capacity, repeated real query reuse, same target.
   for(unsigned i=1;i<=257;++i) {
    backend->clear(&surface,&r,0xF0,0xFF000000+i,0);
    auto ticket=probe_renderer_enqueue_completion();CHECK(ticket>last);last=ticket;
    auto done=probe_renderer_poll_completion();CHECK(done>=observed&&done<=ticket);observed=done;
   }
   probe_renderer_wait_completion(last);CHECK(probe_renderer_poll_completion()==last);
   CHECK(word(0xF0050000)==0xFF000101);
   // Protected CPU reads materialize data even before an explicit ticket wait.
   backend->clear(&surface,&r,0xF0,0xFFABCDEF,0);last=probe_renderer_enqueue_completion();CHECK(last!=0);
   CHECK(word(0xF0050000)==0xFFABCDEF);word(0x80050000)=0xFF112233;
   probe_renderer_wait_completion(last);CHECK(word(0xF0050000)==0xFF112233);
   // A non-page-sized target is not protected and must reject the async path.
   Nv2aSurface small=a;small.color_va=0x80090000;backend->clear(&small,&r,0xF0,0xFF445566,0);
   CHECK(probe_renderer_enqueue_completion()==0);sync_gpu();CHECK(word(small.color_va)==0xFF445566);
   CHECK(probe_renderer_poll_completion()==last);
   backend->clear(&surface,&r,0xF0,0xFF778899,0);last=probe_renderer_enqueue_completion();CHECK(last!=0);
   // Shutdown must drain pending events and materialize targets before unmapping.
   probe_renderer_shutdown();CHECK(word(surface.color_va)==0xFF778899);
  }
  unsigned long long issued=0,done=0,waits=0;double wait_ms=0;
  probe_renderer_queued_completion_stats(&issued,&done,&waits,&wait_ms);
  if(queued_submission&&queue_enabled)CHECK(issued==448&&done==issued);
  std::printf("[QUEUED COMPLETION] issued=%llu done=%llu waited=%llu wait_ms=%.3f failures=%d\n",issued,done,waits,wait_ms,failures);
  probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);return failures?1:0;
 }
 if(completion_benchmark) {
  Nv2aSurface surface=a;surface.color_va=0x80050000;surface.width=surface.height=surface.clear_width=surface.clear_height=64;surface.pitch=256;
  backend->clear(&surface,&r,0xF0,0xFF000000,0);sync_gpu();CHECK(word(surface.color_va)==0xFF000000);
  unsigned long long before=0,reused_before=0,waits=0,reused=0;double ms_before=0,ms=0;
  probe_renderer_completion_stats(&before,&reused_before,&ms_before);
  auto begin=std::chrono::steady_clock::now();
  for(unsigned epoch=0;epoch<128;++epoch){
   backend->clear(&surface,&r,0xF0,0xFF000000+epoch,0);
   for(unsigned repeat=0;repeat<16;++repeat)sync_gpu();
   CHECK(word(epoch%2?0xF0050000:surface.color_va)==0xFF000000+epoch);
  }
  double wall=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
  probe_renderer_completion_stats(&waits,&reused,&ms);
  CHECK(waits-before==(completion_reference?2048:128));CHECK(reused-reused_before==(completion_reference?0:1920));
  std::printf("completion mode=%s waits=%llu reused=%llu wait_ms=%.3f wall_ms=%.3f failures=%d\n",completion_reference?"reference":"reuse",waits-before,reused-reused_before,ms-ms_before,wall,failures);
  probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);return failures?1:0;
 }
 backend->clear(&a,&r,0xF0,0xFFFF0000,0);backend->clear(&b,&r,0xF0,0xFF00FF00,0);
 auto prepare=[&](unsigned source,unsigned bytes,unsigned dest,unsigned dest_bytes) {
  if(reference){sync_gpu();return 1;}
  return probe_renderer_prepare_copy(source,bytes,dest,dest_bytes);
 };
 // Source aliases tiled target A. Destination is unrelated. B stays GPU-owned.
 CHECK(prepare(0x10000,1024,0x30000,1024)==1);
 CHECK(word(0x80010000)==0xFFFF0000);CHECK(word(0x80020000)==(reference?0xFF00FF00:0));
 // A partial CPU destination edit requires preserving the rest of dirty B.
 CHECK(prepare(0x30000,4,0x20000,4)==1);
 CHECK(word(0x80020004)==0xFF00FF00);
 word(0x80020000)=0xFF112233;probe_renderer_note_write(0x20000,4);
 b.clear_x=b.clear_y=2;b.clear_width=b.clear_height=1;
 backend->clear(&b,&r,0xF0,0xFF0000FF,0);sync_gpu();
 CHECK(word(0x80020000)==0xFF112233);CHECK(word(0x80020000+2*64+8)==0xFF0000FF);
 // Dirty target disjoint from both copy ranges remains pending until full sync.
 backend->clear(&a,&r,0xF0,0xFFFFFF00,0);
 CHECK(prepare(0x30000,4,0x40000,4)==1);
 CHECK(word(0x80010000)==(reference?0xFFFFFF00:0xFFFF0000));sync_gpu();CHECK(word(0x80010000)==0xFFFFFF00);
 CHECK(!probe_renderer_prepare_copy(0xFFFFFFFF,4,0,4));
 CHECK(!probe_renderer_prepare_copy(0x3FFFFFF,2,0,4));
 // Real renderer integration, including consumers running during rearm.
 Nv2aSurface tracked=a;tracked.color_va=0x80050000;tracked.width=tracked.height=tracked.clear_width=tracked.clear_height=64;tracked.pitch=256;
 backend->clear(&tracked,&r,0xF0,0xFF334455,0);sync_gpu();
 if(deferred){MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(offset+tracked.color_va),&info,sizeof info);CHECK(info.Protect==PAGE_NOACCESS);
  VirtualQuery(reinterpret_cast<void*>(offset+0xF0050000),&info,sizeof info);CHECK(info.Protect==PAGE_NOACCESS);}
 std::atomic<unsigned> wrong{0};std::thread consumers[4];
 for(unsigned i=0;i<4;++i)consumers[i]=std::thread([&,i]{if(word((i%2?0x80050000:0xF0050000)+i*4)!=0xFF334455)++wrong;});
 for(auto &consumer:consumers)consumer.join();CHECK(!wrong);
 tracked.clear_width=tracked.clear_height=8;
 std::atomic<bool> finished{false};std::atomic<unsigned> writes{0};
 std::thread writer([&]{while(!finished){word(0xF0050000+60*256+240)=0xFF112233;++writes;}});
 while(!writes)SwitchToThread();
 for(unsigned i=0;i<32;++i){backend->clear(&tracked,&r,0xF0,0xFF000000+i,0);sync_gpu();}
 finished=true;writer.join();CHECK(writes>0);CHECK(word(0x80050000+60*256+240)==0xFF112233);
 CHECK(word(0x80050000)==0xFF00001F);
 // Resize at the same address, then a physically overlapping alias: both
 // resources fall back to eager ownership before they can share protected pages.
 tracked.height=tracked.clear_height=128;tracked.clear_width=64;
 backend->clear(&tracked,&r,0xF0,0xFF556677,0);sync_gpu();CHECK(word(0xF0050000+127*256)==0xFF556677);
 Nv2aSurface overlap=tracked;overlap.color_va=0xF0051000;
 backend->clear(&overlap,&r,0xF0,0xFF778899,0);sync_gpu();CHECK(word(0x80051000)==0xFF778899);
 if(deferred){MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(offset+0x80050000),&info,sizeof info);CHECK(info.Protect==PAGE_READWRITE);}
 // Host I/O retires existing and future targets across both aliases.
 Nv2aSurface io=tracked;io.color_va=0x80080000;
 backend->clear(&io,&r,0xF0,0xFF123456,0);sync_gpu();
 if(deferred)host_access(reinterpret_cast<void*>(offset+0xF0080000),4);
 HANDLE pipe_read=nullptr,pipe_write=nullptr;DWORD transferred=0;
 CHECK(CreatePipe(&pipe_read,&pipe_write,nullptr,0));
 if(pipe_read&&pipe_write){
  CHECK(WriteFile(pipe_write,reinterpret_cast<void*>(offset+io.color_va),4,&transferred,nullptr)&&transferred==4);
  CHECK(ReadFile(pipe_read,reinterpret_cast<void*>(offset+0xF0080000),4,&transferred,nullptr)&&transferred==4);
  CLOSE_PIPE(pipe_write);CLOSE_PIPE(pipe_read);
 }
 CHECK(word(io.color_va)==0xFF123456);
 if(deferred){CHECK(delayed_fault(reinterpret_cast<void*>(offset+io.color_va)));
  CHECK(!delayed_fault(reinterpret_cast<void*>(offset+0x800F0000)));}
 backend->clear(&io,&r,0xF0,0xFFABCDEF,0);sync_gpu();
 if(deferred){MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(offset+io.color_va),&info,sizeof info);CHECK(info.Protect==PAGE_READWRITE);}
 io.color_va=0x800A0000;
 if(deferred)host_access(reinterpret_cast<void*>(offset+0xF00A0000),4);
 backend->clear(&io,&r,0xF0,0xFF112244,0);sync_gpu();
 if(deferred){MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(offset+io.color_va),&info,sizeof info);CHECK(info.Protect==PAGE_READWRITE);}
 CHECK(word(io.color_va)==0xFF112244);
 // Immutable texture reuse, writes through either alias, shared/crossed pages,
 // palette mutations, queued edits, host I/O retirement and target reuse.
 Nv2aSurface output=tracked;output.color_va=0x80100000;output.height=output.clear_height=64;
 Nv2aVertex vertices[3]{};vertices[0].x=4;vertices[0].y=4;vertices[1].x=60;vertices[1].y=4;vertices[2].x=4;vertices[2].y=60;
 for(auto &v:vertices){v.rhw=1;v.z=100;v.u=v.v=.5f;for(auto &c:v.color0)c=1;}
 Nv2aTexture tex{};tex.offset=0x80200FFC;tex.width=tex.height=2;tex.pitch=8;tex.color=0x12;tex.valid=1;tex.addr_u=tex.addr_v=3;tex.levels=1;
 Nv2aBatch batch{};batch.vertices=vertices;batch.count=3;batch.state=&r;batch.texture=&tex;
 auto set_tex=[&](uint32_t base,uint32_t color){for(unsigned i=0;i<4;++i)word(base+i*4)=color;};
 auto sample_tex=[&](uint32_t expected){backend->draw(&output,&batch);sync_gpu();CHECK(word(output.color_va+12*256+48)==expected);};
 // A lease begun before lazy device creation must still block later rearming.
 uint32_t saved_texture=tex.offset;tex.offset=0x80220000;
 set_tex(tex.offset,0xFF345678);sample_tex(0xFF345678);
 if(texture_watch){MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(offset+tex.offset),&info,sizeof info);CHECK(info.Protect==PAGE_READWRITE);}
 if(host_io)host_io(reinterpret_cast<void*>(offset+tex.offset),16,0);
 sample_tex(0xFF345678);sample_tex(0xFF345678);tex.offset=saved_texture;
 set_tex(tex.offset,0xFF224466);
 for(unsigned i=0;i<8;++i)sample_tex(0xFF224466);
 unsigned long long skipped=0,faults=0;probe_renderer_texture_stats(&skipped,&faults);if(texture_watch)CHECK(skipped>=7*16);
 if(texture_watch){MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(offset+0xF0201000),&info,sizeof info);CHECK(info.Protect==PAGE_READONLY);}
 if(protection_leases) {
  // Query observes the guest's RW protection, not our internal readonly watch.
  MEMORY_BASIC_INFORMATION info{};void *watched=reinterpret_cast<void*>(offset+tex.offset);
  CHECK(punisher_host_query(watched,&info)==sizeof info);CHECK(info.Protect==PAGE_READWRITE);
  sample_tex(0xFF224466);sample_tex(0xFF224466);
  DWORD old=0;
  CHECK(punisher_host_protect(watched,16,PAGE_READWRITE,&old));CHECK(old==PAGE_READWRITE);
  set_tex(0xF0200FFC,0xFFABCDEF);sample_tex(0xFFABCDEF);sample_tex(0xFFABCDEF);
  std::atomic<bool> stop_queries{false},queries_ok{true};std::atomic<unsigned> query_count{0};
  std::thread query_thread([&]{while(!stop_queries){MEMORY_BASIC_INFORMATION q{};DWORD previous=0;
   if(punisher_host_query(watched,&q)!=sizeof q||q.Protect!=PAGE_READWRITE||
      !punisher_host_protect(watched,16,PAGE_READWRITE,&previous)||previous!=PAGE_READWRITE)queries_ok=false;
   ++query_count;}});
  while(!query_count)SwitchToThread();
  for(unsigned i=0;i<32;++i)sample_tex(0xFFABCDEF);
  stop_queries=true;query_thread.join();CHECK(queries_ok&&query_count>0);
  // The wrapper must preserve a native failure and its error through the end
  // observer, whose own Win32 calls may alter LastError.
  DWORD native_old=0;BOOL native=VirtualProtect(watched,16,0,&native_old);DWORD error=GetLastError();
  CHECK(!native);CHECK(!punisher_host_protect(watched,16,0,&old));CHECK(GetLastError()==error);
  sample_tex(0xFFABCDEF);
  // Use a separate page to prove guest READONLY/NOACCESS are never undone by
  // a later attempted sample/rearm. Restore it explicitly for the shared digest.
  auto saved=tex.offset;tex.offset=0x80230000;set_tex(tex.offset,0xFF345678);sample_tex(0xFF345678);
  watched=reinterpret_cast<void*>(offset+tex.offset);
  CHECK(punisher_host_protect(watched,16,PAGE_READONLY,&old));CHECK(old==PAGE_READWRITE);
  sample_tex(0xFF345678);CHECK(VirtualQuery(watched,&info,sizeof info));CHECK(info.Protect==PAGE_READONLY);
  CHECK(punisher_host_protect(watched,16,PAGE_NOACCESS,&old));CHECK(old==PAGE_READONLY);
  CHECK(VirtualQuery(watched,&info,sizeof info));CHECK(info.Protect==PAGE_NOACCESS);
  CHECK(punisher_host_query(watched,&info)==sizeof info);CHECK(info.Protect==PAGE_NOACCESS);
  CHECK(punisher_host_protect(watched,16,PAGE_READWRITE,&old));CHECK(old==PAGE_NOACCESS);
  std::memset(watched,0,16);tex.offset=saved;set_tex(tex.offset,0xFF224466);sample_tex(0xFF224466);
 }
 // Balanced I/O windows overlap across aliases and page boundaries. The GPU
 // may sample while a synchronous kernel read is blocked, but must not rearm.
 HANDLE lease_read=nullptr,lease_write=nullptr;
 CHECK(CreatePipe(&lease_read,&lease_write,nullptr,0));
 if(lease_read&&lease_write){
  void *destination=reinterpret_cast<void*>(offset+0xF0200FFC);
  if(host_io){host_io(destination,16,1);host_io(reinterpret_cast<void*>(offset+0x80201000),4,1);}
  std::atomic<bool> io_started{false},io_ok{false};
  std::thread reader([&]{DWORD got=0;io_started=true;io_ok=ReadFile(lease_read,destination,16,&got,nullptr)&&got==16;});
  while(!io_started)SwitchToThread();
  sample_tex(0xFF224466);
  if(texture_watch){MEMORY_BASIC_INFORMATION info{};VirtualQuery(destination,&info,sizeof info);CHECK(info.Protect==PAGE_READWRITE);}
  uint32_t colors[4]={0xFF557799,0xFF557799,0xFF557799,0xFF557799};DWORD sent=0;
  CHECK(WriteFile(lease_write,colors,sizeof colors,&sent,nullptr)&&sent==sizeof colors);
  reader.join();CHECK(io_ok);
  if(host_io)host_io(destination,16,0);
  sample_tex(0xFF557799);
  if(texture_watch){MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(offset+0x80201000),&info,sizeof info);CHECK(info.Protect==PAGE_READWRITE);}
  if(host_io)host_io(reinterpret_cast<void*>(offset+0x80201000),4,0);
  sample_tex(0xFF557799);sample_tex(0xFF557799);
  if(texture_watch){MEMORY_BASIC_INFORMATION info{};VirtualQuery(destination,&info,sizeof info);CHECK(info.Protect==PAGE_READONLY);}
  CLOSE_PIPE(lease_read);CLOSE_PIPE(lease_write);
 }
 set_tex(tex.offset,0xFF224466);sample_tex(0xFF224466);
 word(0xF0200000)=0x12345678;sample_tex(0xFF224466); // neighboring write on shared page
 std::atomic<bool> stop_neighbor{false};std::atomic<unsigned> neighbor_writes{0};
 std::thread neighbor([&]{while(!stop_neighbor){*reinterpret_cast<volatile uint32_t*>(offset+0xF0200000)=0x12345678;++neighbor_writes;}});
 while(!neighbor_writes)SwitchToThread();
 for(unsigned i=0;i<32;++i)sample_tex(0xFF224466);
 stop_neighbor=true;neighbor.join();CHECK(neighbor_writes>0);CHECK(word(0x80200000)==0x12345678);
 set_tex(0xF0200FFC,0xFF446688);sample_tex(0xFF446688);
 set_tex(tex.offset,0xFF112233);backend->draw(&output,&batch);
 set_tex(0xF0200FFC,0xFF334455);sample_tex(0xFF334455);
 tex.color=0xB;tex.palette=0x80210000;
 std::memset(reinterpret_cast<void*>(offset+tex.offset),3,4);word(tex.palette+12)=0xFF778899;sample_tex(0xFF778899);
 word(0xF021000C)=0xFFABCDEF;sample_tex(0xFFABCDEF);
 if(texture_watch){probe_renderer_texture_stats(&skipped,&faults);CHECK(faults>=5);}
 // ERROR_IO_PENDING cannot prove kernel access ended: retain permanent fallback.
 if(host_io){host_io(reinterpret_cast<void*>(offset+tex.palette),16,1);host_io(reinterpret_cast<void*>(offset+tex.palette),16,-1);}
 sample_tex(0xFFABCDEF);
 if(texture_watch){MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(offset+tex.palette),&info,sizeof info);CHECK(info.Protect==PAGE_READWRITE);}
 if(deferred)host_access(reinterpret_cast<void*>(offset+0xF021000C),4);
 word(tex.palette+12)=0xFF123456;sample_tex(0xFF123456);
 Nv2aSurface reused=output;reused.color_va=0x80200000;
 backend->clear(&reused,&r,0xF0,0xFF556677,0);sync_gpu();
 tex.offset=reused.color_va;tex.color=0x12;tex.palette=0;sample_tex(0xFF556677);
 probe_renderer_shutdown();
 uint64_t digest=1469598103934665603ull;
 for(unsigned i=0;i<0x4000000;++i){digest^=static_cast<uint8_t*>(physical)[i];digest*=1099511628211ull;}
 std::printf("alias digest %016llX\n",static_cast<unsigned long long>(digest));
 std::printf("alias/ranged-readback checks: %d failures\n",failures);
 probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);
 return failures?1:0;
}
