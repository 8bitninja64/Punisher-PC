#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <chrono>
#include <windows.h>
#include "d3d11_renderer.h"
extern "C" {
int fixed_submission_init(void);
void fixed_submission_bind(void);
void fixed_submission_corrupt(int);
void fixed_submission_limit(unsigned);
void fixed_submission_select(int,int);
unsigned fixed_submission_calls(int);
void fixed_submission_setup(unsigned,unsigned,unsigned,unsigned);
void fixed_submission_clear(void);
void fixed_submission_draw(unsigned,unsigned,unsigned,unsigned);
const void *fixed_submission_pixels(void);
void fixed_submission_drain(void);
}
using Clock=std::chrono::steady_clock;
static unsigned active_sample,active_mode,active_scenario,active_path;
static LONG WINAPI failed(EXCEPTION_POINTERS *e){
 std::fprintf(stderr,"submission exception=%08lx address=%p rva=%llx access=%llu sample=%u mode=%u scenario=%u path=%u\n",e->ExceptionRecord->ExceptionCode,e->ExceptionRecord->ExceptionAddress,
  (unsigned long long)((uintptr_t)e->ExceptionRecord->ExceptionAddress-(uintptr_t)GetModuleHandleW(nullptr)),
  (unsigned long long)e->ExceptionRecord->ExceptionInformation[1],active_sample,active_mode,active_scenario,active_path);
 CONTEXT context=*e->ContextRecord;
 for(unsigned frame=0;frame<20&&context.Rip;++frame){
  DWORD64 base=0;auto *entry=RtlLookupFunctionEntry(context.Rip,&base,nullptr);char name[MAX_PATH]{};
  HMODULE module=nullptr;GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCSTR>(context.Rip),&module);
  if(module)GetModuleFileNameA(module,name,MAX_PATH);
  std::fprintf(stderr,"stack %s + %llx\n",name,(unsigned long long)(context.Rip-(uintptr_t)module));
  if(entry){PVOID handler=nullptr;DWORD64 frame_base=0;RtlVirtualUnwind(UNW_FLAG_NHANDLER,base,context.Rip,entry,&context,&handler,&frame_base,nullptr);}
  else{context.Rip=*reinterpret_cast<DWORD64*>(context.Rsp);context.Rsp+=8;}
 }
 return EXCEPTION_EXECUTE_HANDLER;
}
static uint64_t hash(const void *p){auto *b=static_cast<const unsigned char*>(p);uint64_t h=14695981039346656037ull;for(unsigned i=0;i<16384;++i)h=(h^b[i])*1099511628211ull;return h;}
int main(int argc,char **argv){
 SetUnhandledExceptionFilter(failed);
 bool bench=argc==2&&!std::strcmp(argv[1],"--bench"),broken=argc==2&&!std::strcmp(argv[1],"--broken");if(argc>1&&!bench&&!broken)return 2;
 if(fixed_submission_init())return 1;
 _putenv_s("PUNISHER_RENDERER","d3d11");_putenv_s("PUNISHER_RESIDENT_FIXED","1");probe_renderer_init();fixed_submission_bind();
 fixed_submission_corrupt(broken);
 unsigned failures=0,pairs=0,accepted=0,fallbacks=0,covered=0;uint64_t color_errors=0,coverage_errors=0;
 std::vector<uint32_t> images[2];for(auto &im:images)im.resize(4096);
 if(!bench){
  for(unsigned sample=1;sample<=32;++sample)for(unsigned mode=0;mode<7;++mode)for(unsigned scenario=0;scenario<17;++scenario){
   for(unsigned path=0;path<2;++path){
    active_sample=sample;active_mode=mode;active_scenario=scenario;active_path=path;
    fixed_submission_select(path,scenario==9);fixed_submission_setup(mode,sample,3,scenario);
    fixed_submission_clear();fixed_submission_draw(6,3,scenario==10?6:scenario==11?7:scenario==12?8:5,0);
    std::memcpy(images[path].data(),fixed_submission_pixels(),16384);
    if(path){accepted+=fixed_submission_calls(1);fallbacks+=!fixed_submission_calls(1);}
   }
   ++pairs;uint64_t before=coverage_errors+color_errors;bool nonempty=false;
   for(unsigned p=0;p<4096;++p){coverage_errors+=(images[0][p]!=0xff102030)!=(images[1][p]!=0xff102030);
    nonempty|=images[0][p]!=0xff102030;
    for(unsigned k=0;k<4;++k)color_errors+=std::abs(int((images[0][p]>>(k*8))&255)-int((images[1][p]>>(k*8))&255))>1;}
   covered+=nonempty;if(coverage_errors+color_errors!=before&&failures++<12)std::printf("mismatch sample=%u mode=%u scenario=%u\n",sample,mode,scenario);
  }
  if(!accepted||!fallbacks||!covered)++failures;
  for(unsigned boundary=0;boundary<3;++boundary){
   unsigned count=boundary?768:767,unique=boundary==1?255:256;
   for(unsigned path=0;path<2;++path){
    fixed_submission_select(path,0);fixed_submission_limit(256);fixed_submission_setup(6,0,unique,17);
    fixed_submission_clear();fixed_submission_draw(count,unique,5,0);
    std::memcpy(images[path].data(),fixed_submission_pixels(),16384);
    if(fixed_submission_calls(1)!=(path&&boundary==2))++failures;
   }
   for(unsigned p=0;p<4096;++p)if(images[0][p]!=images[1][p]){++failures;break;}
  }
  std::printf("{\"pairs\":%u,\"covered\":%u,\"accepted\":%u,\"fallback_or_rejected\":%u,\"coverage_errors\":%llu,\"channel_errors\":%llu,\"failures\":%u}\n",pairs,covered,accepted,fallbacks,(unsigned long long)coverage_errors,(unsigned long long)color_errors,failures);
 }else{
  const unsigned counts[3]={3,48,768},unique[3]={3,16,256},iterations[3]={4000,1000,500};
  for(unsigned round=0;round<3;++round)for(unsigned skin:{0u,1u,6u})for(unsigned size=0;size<3;++size)for(unsigned changing=0;changing<2;++changing)for(unsigned order=0;order<2;++order){
   unsigned path=order^(round&1);fixed_submission_select(path,0);fixed_submission_setup(skin,0,unique[size],17);fixed_submission_clear();
   for(unsigned warm=0;warm<16;++warm)fixed_submission_draw(counts[size],unique[size],5,changing?warm+1:0);
   fixed_submission_pixels();fixed_submission_clear();
   auto begin=Clock::now();
   for(unsigned draw=0;draw<iterations[size];++draw)fixed_submission_draw(counts[size],unique[size],5,changing?draw+1:0);
   fixed_submission_drain();auto submitted=Clock::now();auto *pixels=static_cast<const uint32_t*>(fixed_submission_pixels());auto finished=Clock::now();auto digest=hash(pixels);
   unsigned visible=0;for(unsigned i=0;i<4096;++i)visible+=pixels[i]!=0xff102030;
   if(!visible){std::fprintf(stderr,"timing workload has no visible pixels\n");++failures;}
   std::printf("{\"round\":%u,\"skin\":%u,\"vertices\":%u,\"unique\":%u,\"changing\":%u,\"gpu_fixed\":%u,\"batches\":%u,\"submit_ms\":%.6f,\"total_ms\":%.6f,\"accepted\":%u,\"visible_pixels\":%u,\"digest\":\"%016llx\"}\n",round,skin,counts[size],unique[size],changing,path,iterations[size],std::chrono::duration<double,std::milli>(submitted-begin).count(),std::chrono::duration<double,std::milli>(finished-begin).count(),fixed_submission_calls(1),visible,(unsigned long long)digest);
  }
 }
 probe_renderer_shutdown();return failures||color_errors||coverage_errors?1:0;
}
