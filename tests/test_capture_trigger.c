#define main upstream_backend_main
#include "nv2a_ffp_backend_test.c"
#undef main
#include <windows.h>

extern void nv2a_pb_exec_report(void);
static int exists(const char *path) { return GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES; }

int main(void) {
    char temporary[MAX_PATH], trigger[MAX_PATH], prefix[MAX_PATH+16], first[MAX_PATH+32], second[MAX_PATH+32];
    if(!GetTempPathA(sizeof temporary,temporary)||!GetTempFileNameA(temporary,"pfc",0,trigger))return 2;
    remove(trigger); // Only the unique empty file just allocated by this test.
    snprintf(prefix,sizeof prefix,"%s_scene",trigger);
    snprintf(first,sizeof first,"%s00000.bmp",prefix);snprintf(second,sizeof second,"%s00001.bmp",prefix);
    _putenv_s("RECOMP_FB_DUMP",prefix);_putenv_s("RECOMP_FB_DUMP_FLIPS",trigger);
    nv2a_backend_register(&s_backend);
    m(0x0208,8);m(0x0200,4u<<16);m(0x0204,4u<<16);m(0x020C,16);m(0x0210,0x8000);
    for(unsigned i=0;i<16;++i)put32(0x8000+i*4,0xFF123456);
    // Reports before/after a disabled capture must never masquerade as flips.
    nv2a_pb_exec_report();CHECK(!exists(first));m(0x0130,0);CHECK(!exists(first));
    FILE *f=fopen(trigger,"wb");if(!f)return 2;fclose(f);
    m(0x0130,0);CHECK(exists(first));
    unsigned char pixels[103]={0};f=fopen(first,"rb");
    if(f){CHECK(fread(pixels,1,sizeof pixels,f)==102);fclose(f);
        CHECK(pixels[0]=='B' && pixels[1]=='M' && pixels[54]==0x56 && pixels[55]==0x34 && pixels[56]==0x12);}
    else s_fail=1;
    remove(trigger);m(0x0130,0);nv2a_pb_exec_report();CHECK(!exists(second));
    // Legacy report captures remain available when flip mode is not requested.
    _putenv_s("RECOMP_FB_DUMP_FLIPS","");nv2a_pb_exec_report();CHECK(exists(second));
    for(unsigned i=0;i<5;++i){char path[MAX_PATH+32];snprintf(path,sizeof path,"%s%05u.bmp",prefix,i);remove(path);}
    if(!s_fail)puts("Only completed requested flips are captured; legacy reports remain available");
    return s_fail;
}
