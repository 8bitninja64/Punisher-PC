/* Isolate the matrix-layout opportunity before any executor integration. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "prepared_skinning.h"

static uint32_t random_state=0x92ac51u;
static float finite_value(void){
    random_state=random_state*1664525u+1013904223u;
    uint32_t bits=(random_state&0x807fffffu)|((120u+(random_state>>27)%15u)<<23);
    float result;memcpy(&result,&bits,4);return result;
}
static uint64_t hash(const void *data,size_t count){
    const unsigned char *bytes=data;uint64_t value=14695981039346656037ull;
    while(count--)value=(value^*bytes++)*1099511628211ull;return value;
}
__declspec(noinline) static void original(unsigned mode,const float *matrices,const float *position,const float *weights,float *out){
    nv2a_skin_transform(mode,matrices,position,weights,out);
}
__declspec(noinline) static void candidate(unsigned mode,const Nv2aSkinPrepared *matrices,const float *position,const float *weights,float *out){
    nv2a_skin_transform_prepared(mode,matrices,position,weights,out);
}
int main(int argc,char **argv){
    unsigned failures=0,checks=0;
    float values[72],reference[4],out[4];Nv2aSkinPrepared prepared;
    for(unsigned sample=0;sample<16384;++sample){
        for(unsigned i=0;i<72;++i)values[i]=finite_value();
        values[67]=(sample&1)?1.0f:0.0f;
        if(sample%11==0)memset(values+68,0,16);
        nv2a_skin_prepare(values,&prepared);
        for(unsigned mode=0;mode<7;++mode){
            nv2a_skin_transform_scalar(mode,values,values+64,values+68,reference);
            nv2a_skin_transform_prepared(mode,&prepared,values+64,values+68,out);
            failures+=memcmp(reference,out,16)!=0;++checks;
        }
        /* Matrix edits must be visible after refresh; a deliberately stale
         * prepared object is separately rejected by the negative control. */
        values[sample%64]*=-1;nv2a_skin_prepare(values,&prepared);
        nv2a_skin_transform(sample%7,values,values+64,values+68,reference);
        nv2a_skin_transform_prepared(sample%7,&prepared,values+64,values+68,out);
        failures+=memcmp(reference,out,16)!=0;++checks;
    }
    memset(values,0,sizeof values);values[0]=values[5]=values[10]=values[15]=1;values[64]=1;
    nv2a_skin_prepare(values,&prepared);values[0]=2;
    nv2a_skin_transform(0,values,values+64,values+68,reference);
    nv2a_skin_transform_prepared(0,&prepared,values+64,values+68,out);
    failures+=memcmp(reference,out,16)==0;++checks;
    printf("prepared skinning checks=%u failures=%u\n",checks,failures);
    if(failures||argc<2||strcmp(argv[1],"--bench"))return failures?1:0;
    enum {lanes=4096,repeats=128};
    float (*inputs)[8]=malloc(lanes*sizeof *inputs),(*results)[4]=malloc(lanes*sizeof *results);
    if(!inputs||!results)return 2;
    for(unsigned i=0;i<lanes;++i)for(unsigned j=0;j<8;++j)inputs[i][j]=finite_value();
    for(unsigned i=0;i<64;++i)values[i]=finite_value();
    LARGE_INTEGER frequency,begin,end;QueryPerformanceFrequency(&frequency);
    const unsigned periods[]={1,3,16,256};
    for(unsigned mode=1;mode<=6;++mode)for(unsigned p=0;p<4;++p)
        for(unsigned pair=0;pair<3;++pair)for(unsigned order=0;order<2;++order){
            unsigned compact=order^(pair&1),period=periods[p];
            QueryPerformanceCounter(&begin);
            for(unsigned repeat=0;repeat<repeats;++repeat)for(unsigned i=0;i<lanes;++i){
                // Both modes receive the same actual matrix updates. Preparation
                // is timed, including the deliberately hostile every-vertex case.
                if(i%period==0){values[3]=(float)(i/period%13)*.125f;if(compact)nv2a_skin_prepare(values,&prepared);}
                if(compact)candidate(mode,&prepared,inputs[i],inputs[i]+4,results[i]);
                else original(mode,values,inputs[i],inputs[i]+4,results[i]);
            }
            QueryPerformanceCounter(&end);
            printf("[PREPARED] {\"mode\":%u,\"period\":%u,\"pair\":%u,\"prepared\":%u,\"transforms\":%u,\"ms\":%.6f,\"digest\":\"%016llX\"}\n",
                mode,period,pair,compact,lanes*repeats,1000.0*(end.QuadPart-begin.QuadPart)/frequency.QuadPart,
                (unsigned long long)hash(results,lanes*sizeof *results));
        }
    free(results);free(inputs);return 0;
}
