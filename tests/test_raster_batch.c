/* Reuse the pinned upstream synthetic memory and raster-order harness. */
#define main upstream_raster_main
#include "nv2a_raster_batch_test.c"
#undef main
#include "d3d8_swizzle.h"
#include <time.h>

static void test_env(const char *key, const char *value)
{
#ifdef _WIN32
    _putenv_s(key,value);
#else
    if (*value) setenv(key,value,1); else unsetenv(key);
#endif
}

static double test_now(void)
{
#ifdef _WIN32
    LARGE_INTEGER f,t;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&t);
    return (double)t.QuadPart/f.QuadPart;
#else
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec+t.tv_nsec/1e9;
#endif
}

static int default_test(void)
{
    if (upstream_raster_main()) return 1;
    const uint32_t sizes[][2] = {{8,4},{4,8},{16,16},{32,2},{2,32}};
    uint32_t decoded[256];
    for (unsigned n=0;n<sizeof sizes/sizeof sizes[0];++n) {
        Nv2aTexture tex = {0};
        uint32_t mx,my;
        tex.offset=COLOR_AT;tex.width=sizes[n][0];tex.height=sizes[n][1];
        tex.color=0x06;tex.levels=1;
        xbox_swizzle_masks(tex.width,tex.height,&mx,&my);
        for (unsigned pass=0;pass<2;++pass) {
            for(uint32_t y=0;y<tex.height;++y) for(uint32_t x=0;x<tex.width;++x) {
                uint32_t offset=swizzle_deposit(x,mx)|swizzle_deposit(y,my);
                ((uint32_t *)(s_mem+COLOR_AT))[offset]=0xFF000000u|(pass<<16)|(y<<8)|x;
            }
            if(!nv2a_backend_decode_texture(&tex,decoded)) return 2;
            for(uint32_t y=0;y<tex.height;++y) for(uint32_t x=0;x<tex.width;++x)
                if(decoded[y*tex.width+x]!=(0xFF000000u|(pass<<16)|(y<<8)|x)) {
                    printf("Decoder mismatch dimensions %ux%u pass %u at %u,%u\n",
                           tex.width,tex.height,pass,x,y);return 3;
                }
        }
    }
    puts("Texture decoder follows changing layout and live texels");
    return 0;
}

static int deferred_test(int defer)
{
    static const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    int drawn;
    test_env("RECOMP_RASTER_THREADS","4");
    test_env("RECOMP_RASTER_DEFER",defer?"1":"");
    m(0x0208,0x0008);m(0x0200,W<<16);m(0x0204,H<<16);
    m(0x020C,W*4);m(0x0210,COLOR_AT);
    for(unsigned i=0;i<16;++i) mf(0x0680+i*4,identity[i]);
    m(0x1E94,0);
    m(0x1720,POS_AT);m(0x1760,2|(3<<4)|(12<<8));
    m(0x172C,DIFF_AT);m(0x176C,0|(4<<4)|(4<<8));
    for(int i=0;i<QUADS;++i) {
        int w=16+(int)(lcg()%80),h=16+(int)(lcg()%80);
        qx0[i]=(int)(lcg()%(W-w));qy0[i]=(int)(lcg()%(H-h));
        qx1[i]=qx0[i]+w;qy1[i]=qy0[i]+h;qc[i]=colour(i);
    }
    emit_quads(0,QUADS);clear_surface();
    for(int i=0;i<QUADS;++i) draw_quads(i,i+1);
    /* Input arrays can be reused after their draw was consumed. */
    memset(s_mem+POS_AT,0,QUADS*6*12);
    memset(s_mem+DIFF_AT,0,QUADS*6*4);
    nv2a_pb_set_semaphore_target(0x7F000);
    m(0x1D70,0x12345678);
    if(*(uint32_t *)(s_mem+0x7F000)!=0x12345678 || verify(QUADS,&drawn)) return 10;
    /* State changes drain the previous target before selecting a new one. */
    emit_quads(0,QUADS);clear_surface();
    for(int i=0;i<QUADS;++i) draw_quads(i,i+1);
    m(0x0210,0x30000);
    if(verify(QUADS,&drawn)) return 11;
    m(0x0210,COLOR_AT);clear_surface();
    /* A changed alpha test must not retroactively reject earlier draws. */
    for(int i=0;i<QUADS;++i) draw_quads(i,i+1);
    m(0x0300,1);m(0x033C,0x0200); /* enable NEVER */
    draw_quads(0,QUADS);
    m(0x0300,0);
    if(verify(QUADS,&drawn)) return 13;
    clear_surface();
    /* Exercise multiple capacity flushes, then the explicit scan-end boundary. */
    double start=test_now();
    int repeats=getenv("RECOMP_RASTER_BENCH") ? 500 : 24;
    for(int run=0;run<repeats;++run)
        for(int i=0;i<QUADS;++i) draw_quads(i,i+1);
    nv2a_pb_exec_flush();
    printf("Raster timing %s %.6f seconds\n", defer?"deferred":"immediate",test_now()-start);
    if(verify(QUADS,&drawn)) return 12;
    printf("Deferred raster: ordering, owned vertices, fence, surface change and capacity pass\n");
    return 0;
}

int main(int argc, char **argv)
{
    return argc>1 ? deferred_test(!strcmp(argv[1],"--deferred")) : default_test();
}
