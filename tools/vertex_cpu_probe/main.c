/* Same captured workload and replay implementation for compiler comparisons. */
#include "nv2a_vsh_interp.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef struct {
    unsigned magic,start,context,count;
    unsigned program[136][4];
    float constants[192][4],input[16][4];
    Nv2aVshOutput expected;
} Record;
int main(int argc,char **argv) {
    LARGE_INTEGER frequency,start,end;
    unsigned total=0,failed=0;
    double elapsed=0;
    if(argc<2)return 2;
    QueryPerformanceFrequency(&frequency);
    for(unsigned file=0;file<256;++file) {
        char path[2048];Record r;Nv2aVshOutput result;FILE *f;
        snprintf(path,sizeof path,"%s/vertex%04u.bin",argv[1],file);
        f=fopen(path,"rb");if(!f)break;
        int valid=fread(&r,sizeof r,1,f)==1&&fgetc(f)==EOF;
        fclose(f);
        if(!valid||sizeof r!=5648||r.magic!=0x56534332||r.context||r.start>=136||!r.count||r.count>136-r.start)return 2;
        nv2a_vsh_set_load_slot(0);
        for(unsigned i=0;i<136;++i)for(unsigned j=0;j<4;++j)nv2a_vsh_program_word(r.program[i][j]);
        nv2a_vsh_set_start_slot(r.start);nv2a_vsh_set_cxt_write(0);
        for(unsigned i=0;i<192;++i)nv2a_vsh_set_constant(i,r.constants[i]);
        if(!nv2a_vsh_run(r.input,&result)||memcmp(&result,&r.expected,sizeof result))++failed;
        QueryPerformanceCounter(&start);
        for(unsigned repeat=0;repeat<65536;++repeat)nv2a_vsh_run(r.input,&result);
        QueryPerformanceCounter(&end);
        elapsed+=(double)(end.QuadPart-start.QuadPart)*1000/frequency.QuadPart;
        if(memcmp(&result,&r.expected,sizeof result))++failed;
        ++total;
    }
    printf("records=%u failures=%u vertices=%u ms=%.6f ns_per_vertex=%.3f\n",total,failed,total*65536,elapsed,elapsed*1000000/(total?total*65536:1));
    return !total||failed?1:0;
}
