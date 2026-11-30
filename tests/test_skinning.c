#include <math.h>
#include <stdint.h>
#include <string.h>
#include "nv2a_skinning.h"
int main(void)
{
    float matrices[64] = {0}, p[4] = {2,3,4,1}, weights[4] = {.1f,.2f,.3f,.4f}, out[4];
    for (unsigned i=0;i<4;++i) {
        for(unsigned j=0;j<4;++j) matrices[i*16+j*4+j]=1;
        matrices[i*16+3]=(float)(10*i);
    }
    /* All modes, with distinct translations so omitted matrices are visible. */
    const float x[7]={2,11,2.6f,18,9.2f,22,22};
    const float w[7]={1,1,.3f,1,.6f,1,1};
    for(unsigned mode=0;mode<7;++mode) {
        nv2a_skin_transform(mode,matrices,p,weights,out);
        if(fabsf(out[0]-x[mode])>1e-5f || fabsf(out[3]-w[mode])>1e-5f) return 1;
    }
    p[3]=0;
    nv2a_skin_transform(5,matrices,p,weights,out);
    if(fabsf(out[0]-2)>1e-5f || out[3]!=0) return 2;
    /* Differential coverage with nontrivial finite mantissas and exponents. */
    uint32_t random = 0x53ac19u;
    for (unsigned sample=0;sample<8192;++sample) {
        float values[72], reference[4];
        for (unsigned j=0;j<72;++j) {
            random=random*1664525u+1013904223u;
            uint32_t bits=(random & 0x807fffffu) | ((120u+(random>>27)%15u)<<23);
            memcpy(&values[j],&bits,4);
        }
        values[67]=(sample & 1) ? 1.0f : 0.0f;
        nv2a_skin_transform_scalar(sample%7,values,values+64,values+68,reference);
        nv2a_skin_transform(sample%7,values,values+64,values+68,out);
        if(memcmp(reference,out,sizeof(out))) return 3;
    }
    return 0;
}
