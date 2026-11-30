#define main upstream_backend_main
#include "nv2a_ffp_backend_test.c"
#undef main
#include <windows.h>

static void draw_lit(void) {
    int before=s_be.draws;
    m(0x17FC,5);
    for(unsigned repeat=0;repeat<2;++repeat)for(unsigned v=0;v<3;++v)m(0x1808,v);
    m(0x17FC,0);
    CHECK(s_be.draws==before+1 && s_be.count==6);
}

static void setup(unsigned mode,unsigned sample) {
    m(0x1E94,0);m(0x1E98,0);m(0x0328,mode);
    m(0x0314,1);m(0x0298,0);m(0x03BC,1|(2u<<2));
    m(0x1720,0x2000);m(0x1760,2|(4<<4)|(16<<8));
    m(0x1724,0x7000);m(0x1764,2|(4<<4)|(16<<8));
    m(0x1728,0x4000);m(0x1768,2|(3<<4)|(16<<8));
    m(0x172C,0x6000);m(0x176C,2|(4<<4)|(16<<8));
    const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    for(unsigned k=0;k<4;++k)for(unsigned i=0;i<16;++i){
        mf(0x0480+64*k+4*i,identity[i]+(i==3?10.0f*k:0));
        mf(0x0580+64*k+4*i,identity[i]);
        if(!k)mf(0x0680+4*i,identity[i]);
    }
    for(unsigned v=0;v<3;++v){
        const float pos[4]={v==1?4.0f:2.0f,v==2?5.0f:3.0f,4,1};
        for(unsigned i=0;i<4;++i){
            putf(0x2000+16*v+4*i,pos[i]);
            putf(0x7000+16*v+4*i,.1f*(i+1));
            putf(0x4000+16*v+4*i,i==2?1.0f:0.0f);
            putf(0x6000+16*v+4*i,.15f*(i+1));
        }
    }
    const float eye_x[7]={2,11,2.6f,18,9.2f,22,22},eye_w[7]={1,1,.3f,1,.6f,1,1};
    for(unsigned light=0;light<8;++light)for(unsigned off=0;off<0x80;off+=4)mf(0x1000+128*light+off,0);
    mf(0x100C,.5f);mf(0x103C,1);
    mf(0x1090,.8f);mf(0x10A4,100);
    mf(0x10DC,eye_x[mode]);mf(0x10E0,3*eye_w[mode]);mf(0x10E4,4*eye_w[mode]+2);
    mf(0x10E8,1);mf(0x10EC,0);mf(0x10F0,.25f);
    mf(0x0A10,.1f);mf(0x0A14,0);mf(0x0A18,0);mf(0x03B4,1);
    if(!sample)return;
    // Change both memory and state between draws: no cross-draw reuse is legal.
    for(unsigned k=0;k<4;++k){
        mf(0x0480+64*k+3*4,(float)(sample%13)*.03125f+k*.4f);
        mf(0x0480+64*k+7*4,(float)(sample%17)*.015625f-k*.2f);
        mf(0x0580+64*k+1*4,(float)(sample%11)*.0625f-k*.1f);
        mf(0x0580+64*k+6*4,(float)(sample%7)*.03125f+k*.05f);
    }
    for(unsigned v=0;v<3;++v)for(unsigned i=0;i<4;++i){
        float weight=.03125f*((sample+3*i+v)%17+1);
        putf(0x7000+16*v+4*i,weight);
        mf(0x1A10+4*i,weight); // current weights exercise absent array path
        putf(0x4000+16*v+4*i,sample%17==0?0:(float)((int)((sample+v+3*i)%13)-6)*.125f);
        putf(0x6000+16*v+4*i,(float)((int)((sample+2*v+i)%19)-3)*.125f);
    }
    // Projection uses position w, while unskinned lighting historically uses
    // implicit w=1. Reuse must preserve that distinction.
    for(unsigned v=0;v<3;++v)putf(0x200C+16*v,.5f+.125f*(sample%13));
    if(sample&1)m(0x1764,0);
    if(sample%19==0)m(0x1768,0); // missing normals fall back to vertex colour
    if(sample%23==0)m(0x0314,0);
    if(sample%5==0)m(0x176C,0);
    m(0x0298,((sample%3)<<2)|(((sample/3)%3)<<4));
    m(0x03BC,(sample%4)|(((sample/4)%4)<<2));
    mf(0x10A4,sample%3==0?.5f:100);
    mf(0x10E8,.75f);mf(0x10EC,.125f);mf(0x10F0,.03125f);
}

int main(int argc,char **argv) {
    const char *dump=NULL;int bench=0,flip=0;
    for(int i=1;i<argc;++i){
        if(!strcmp(argv[i],"--dump") && i+1<argc)dump=argv[++i];
        else if(!strcmp(argv[i],"--bench"))bench=1;
        else if(!strcmp(argv[i],"--flip-normals"))flip=1;
        else return 2;
    }
    if(flip)_putenv_s("RECOMP_FFP_FLIP_NORMALS","1");
    // The upstream hand-calculated lighting checks have zero eye-space z,
    // so enabling normal flips leaves those expected values unchanged.
    if(upstream_backend_main())return 1;
    CHECK(flip==(getenv("RECOMP_FFP_FLIP_NORMALS")!=NULL));
    m(0x0208,8);m(0x0200,64<<16);m(0x0204,64<<16);m(0x020C,(256<<16)|256);
    for(unsigned mode=0;mode<7;++mode){
        setup(mode,0);draw_lit();
        if(!flip){
            CHECK(near_(s_be.v[0].color0[0],.6f) && near_(s_be.v[0].color0[1],.4f));
            CHECK(s_be.v[0].diffuse==0xFF996600u);
        }
    }
    FILE *file=dump?fopen(dump,"wb"):NULL;if(dump&&!file)return 2;
    uint64_t hash=14695981039346656037ull;unsigned cases=0;
    for(unsigned sample=1;sample<=512;++sample)for(unsigned mode=0;mode<7;++mode){
        setup(mode,sample);draw_lit();++cases;
        const unsigned char *bytes=(const unsigned char *)s_be.v;
        size_t count=6*sizeof(Nv2aVertex);
        if(file && fwrite(bytes,1,count,file)!=count){fclose(file);return 2;}
        for(size_t i=0;i<count;++i)hash=(hash^bytes[i])*1099511628211ull;
    }
    if(file && fclose(file))return 2;
    printf("lighting corpus cases=%u bytes=%zu digest=%016llX failures=%d\n",cases,cases*6*sizeof(Nv2aVertex),(unsigned long long)hash,s_fail);
    if(bench){
        LARGE_INTEGER f,a,b;QueryPerformanceFrequency(&f);
        for(unsigned round=0;round<3;++round)for(unsigned mode=0;mode<=6;mode+=6){
            FILETIME created,exited,kernel_a,user_a,kernel_b,user_b;
            setup(mode,0);GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel_a,&user_a);QueryPerformanceCounter(&a);
            for(unsigned i=0;i<500000;++i)draw_lit();
            QueryPerformanceCounter(&b);
            GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel_b,&user_b);
            uint64_t cpu_a=((uint64_t)kernel_a.dwHighDateTime<<32)+kernel_a.dwLowDateTime+((uint64_t)user_a.dwHighDateTime<<32)+user_a.dwLowDateTime;
            uint64_t cpu_b=((uint64_t)kernel_b.dwHighDateTime<<32)+kernel_b.dwLowDateTime+((uint64_t)user_b.dwHighDateTime<<32)+user_b.dwLowDateTime;
            printf("lighting transport round=%u mode=%u batches=500000 ms=%.6f cpu_ms=%.6f failures=%d\n",round,mode,1000.0*(b.QuadPart-a.QuadPart)/f.QuadPart,(cpu_b-cpu_a)/10000.0,s_fail);
        }
    }
    return s_fail?1:0;
}
