/* Actual window/presenter replay; no guest, assets, saves, or graphics workload.
 * Measures host presentation cadence only, not game throughput or scanout. */
#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "fb_present.c"
static uint32_t pixels[640*480];
static int overlay_fixture;
static unsigned consumed;
static uint32_t overlay_regs[0x1000/4];
ptrdiff_t xbox_GetMemoryOffset(void) { return (ptrdiff_t)pixels-(overlay_fixture?0x80000000ull:0x10000); }
bool nv2a_hook_pvideo_snapshot(uint32_t regs[0x1000/4]) { if(!overlay_fixture)return false;memcpy(regs,overlay_regs,sizeof overlay_regs);return true; }
void nv2a_hook_pvideo_consume(unsigned bank) { ++consumed;overlay_regs[NV_PVIDEO_BUFFER/4]&=~(1u<<(bank*4)); }
void recomp_exit_hook_run(const char *why) { (void)why; }
typedef struct { unsigned long long id; long long ready,begin,end; } Row;
static Row rows[10000]; static unsigned count;
static void trace_show(unsigned long long id,LARGE_INTEGER ready,LARGE_INTEGER begin,LARGE_INTEGER end)
{
    if(count<10000 && id) rows[count++]=(Row){id,ready.QuadPart,begin.QuadPart,end.QuadPart};
}
#ifdef EVENT_CONTRACT
static int contract(void)
{
    unsigned checks=0;
#define CHECK(x) do { ++checks;if(!(x)){fprintf(stderr,"contract failed line %d: %s\n",__LINE__,#x);return 20;} } while(0)
    s_fb_width=2;s_fb_height=1;s_rgb=calloc(2,4);CHECK(s_rgb!=NULL);
    overlay_fixture=1;unsigned char *src=(unsigned char *)pixels;
    src[0]=16;src[1]=128;src[2]=235;src[3]=128;
    overlay_regs[NV_PVIDEO_BUFFER/4]=1;
    overlay_regs[NV_PVIDEO_LIMIT/4]=4;
    overlay_regs[NV_PVIDEO_SIZE_IN/4]=(1u<<16)|2;
    overlay_regs[NV_PVIDEO_SIZE_OUT/4]=(1u<<16)|2;
    overlay_regs[NV_PVIDEO_FORMAT/4]=(1u<<16)|4;
    overlay_regs[NV_PVIDEO_DS_DX/4]=1u<<20;overlay_regs[NV_PVIDEO_DT_DY/4]=1u<<20;
    CHECK(fb_overlay()==1);CHECK(consumed==1);CHECK(s_rgb[0]==0xff000000u && s_rgb[1]==0xffffffffu);
    memset(src,0,4);memset(s_rgb,0,8);
    CHECK(fb_overlay()==0);CHECK(consumed==1);CHECK(s_rgb[1]==0xffffffffu);
    overlay_regs[NV_PVIDEO_STOP/4]=1;memset(s_rgb,0,8);
    CHECK(fb_overlay()==1);CHECK(s_pvideo_source==NULL);CHECK(s_rgb[1]==0);CHECK(fb_overlay()==0);
    overlay_fixture=0;InterlockedExchange(&s_fb_running,1);
    s_frame_ready=CreateEventW(NULL,FALSE,FALSE,NULL);CHECK(s_frame_ready!=NULL);
    pixels[0]=0x112233;pixels[1]=0x445566;
    xbox_FramebufferWindowPresent(0x10000,8);
    CHECK(WaitForSingleObject(s_frame_ready,0)==WAIT_OBJECT_0);
    CHECK(WaitForSingleObject(s_frame_ready,0)==WAIT_TIMEOUT);
    pixels[0]=0;pixels[1]=0;unsigned long long serial=0;
    CHECK(fb_copy_presented_frame(s_rgb,&serial)==1);CHECK(serial==1);CHECK(s_rgb[0]==0x112233 && s_rgb[1]==0x445566);
    for(unsigned i=2;i<=100;i++){pixels[0]=pixels[1]=i;xbox_FramebufferWindowPresent(0x10000,8);}
    CHECK(WaitForSingleObject(s_frame_ready,0)==WAIT_OBJECT_0);
    CHECK(fb_copy_presented_frame(s_rgb,&serial)==1 && serial==100 && s_rgb[0]==100 && s_rgb[1]==100);
    AcquireSRWLockExclusive(&s_present_lock);CloseHandle(s_frame_ready);s_frame_ready=NULL;ReleaseSRWLockExclusive(&s_present_lock);
    CHECK(InterlockedExchange(&s_fb_running,0)==1);
    free(s_present[0]);free(s_present[1]);free(s_rgb);
    printf("%u presentation ownership/notification/overlay checks passed\n",checks);
    return 0;
#undef CHECK
}
#endif
int main(int argc,char **argv)
{
#ifdef EVENT_CONTRACT
    if(argc==2 && !strcmp(argv[1],"--contract"))return contract();
#endif
    if(argc!=4) return 2;
    FILE *input=fopen(argv[1],"r"); if(!input)return 3;
    char line[1024]; double times[600]; unsigned n=0;
    fgets(line,sizeof line,input);
    while(n<600 && fgets(line,sizeof line,input))times[n++]=strtod(line,NULL);
    fclose(input); if(n!=600)return 4;
    _putenv_s("RECOMP_CLOSE_KEEPS_RUNNING","1");
    _putenv_s("RECOMP_WINDOW_SCALE","1");
    _putenv_s("RECOMP_D3D_PRESENT",argv[2]);
    _putenv_s("RECOMP_PRESENT_VSYNC","1");
    timeBeginPeriod(1);
    InterlockedExchange(&s_fb_running,1);
    HANDLE thread=CreateThread(NULL,0,fb_thread,NULL,0,NULL); if(!thread)return 5;
    HANDLE timer=CreateWaitableTimerExW(NULL,NULL,2,TIMER_ALL_ACCESS);if(!timer)return 6;
    Sleep(600);
    LARGE_INTEGER freq,start,now;QueryPerformanceFrequency(&freq);QueryPerformanceCounter(&start);
    double deadline=0;
    for(unsigned i=0;i<n;i++) {
        deadline+=times[i];
        for(;;) {
            QueryPerformanceCounter(&now);
            double remain=deadline-(now.QuadPart-start.QuadPart)*1000.0/freq.QuadPart;
            if(remain<=0)break;
            LARGE_INTEGER due;due.QuadPart=-(long long)(remain*10000.0);
            if(!SetWaitableTimer(timer,&due,0,NULL,NULL,FALSE) || WaitForSingleObject(timer,1000)!=WAIT_OBJECT_0)return 7;
        }
        /* Distinct whole-frame colors expose stale/partial display visually. */
        uint32_t color=((i*13)&255)<<16|((i*7)&255)<<8|((i*3)&255);
        for(unsigned j=0;j<640*480;j++)pixels[j]=color;
        xbox_FramebufferWindowPresent(0x10000,640*4);
        xbox_FramebufferWindowFrameStats(1);
    }
    Sleep(100);InterlockedExchange(&s_fb_running,0);
    if(WaitForSingleObject(thread,3000)!=WAIT_OBJECT_0)return 8;
    CloseHandle(thread);CloseHandle(timer);timeEndPeriod(1);
    FILE *out=fopen(argv[3],"w");if(!out)return 9;
    fprintf(out,"id,ready_ms,submit_ms,return_ms\n");
    for(unsigned i=0;i<count;i++)fprintf(out,"%llu,%.6f,%.6f,%.6f\n",rows[i].id,(rows[i].ready-start.QuadPart)*1000.0/freq.QuadPart,(rows[i].begin-start.QuadPart)*1000.0/freq.QuadPart,(rows[i].end-start.QuadPart)*1000.0/freq.QuadPart);
    if(fclose(out))return 10;
    printf("%u frames published, %u presentation calls\n",n,count);
    return count==10000?11:0;
}
