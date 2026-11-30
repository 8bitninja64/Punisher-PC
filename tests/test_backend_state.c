#define main upstream_backend_main
#include "nv2a_ffp_backend_test.c"
#undef main
#include "nv2a_vsh_interp.h"

static int submissions, completions, resets;
static void submit_work(void){submissions++;}
static void finish_work(void){CHECK(*(uint32_t *)(s_mem+0x9000)==0);completions++;}
static uint32_t hardware_count(int reset){if(reset)resets++;return 123;}
static int image_calls;
static int image_method(uint32_t sub,uint32_t method,uint32_t param){
    CHECK(sub==2 && method==0x308 && param==0x10001);image_calls++;
    nv2a_pb_exec_finish();return 1;
}
static int full_draws;
static void full_draw(const Nv2aSurface *surface,const Nv2aBatch *batch)
{
    full_draws++;
    CHECK(surface->format==0x0008 && surface->clip_x==0 && surface->clip_y==0);
    CHECK(surface->clear_x==2 && surface->clear_y==3 && surface->clear_width==19 && surface->clear_height==28);
    CHECK(batch->state->zeta_pitch==256 && batch->state->zpass_enable==1);
    CHECK(batch->combiner && batch->combiner->color_icw[0]==0x08040000);
    CHECK(batch->combiner && batch->combiner->stage_program==0x8421);
    CHECK(batch->combiner && batch->combiner->other_stage_input==0x210000);
    CHECK(batch->clip_plane_mode==0x1234 && batch->fog_color==0xAABBCCDD);
    for(unsigned st=0;st<4;++st) {
        const Nv2aTexture *t=&batch->textures[st];
        CHECK(t->valid && t->palette==0x6000 && t->offset==0x7000+st*64);
        CHECK(t->width==4 && t->height==4 && t->border==0x12345678);
        CHECK(t->border_color==1 && t->cube==(st==3));
        CHECK(t->addr_u==4 && t->addr_v==3 && t->filter==0x02020000);
        CHECK(near_(batch->vertices[0].texcoord[st][0],0.1f+st));
        CHECK(near_(batch->vertices[0].texcoord[st][3],2.0f+st));
        /* NV097 method order is 00, 01, 11, 10; stage zero discards writes. */
        const unsigned order[4]={0,1,3,2};
        for(unsigned k=0;k<4;++k)
            CHECK(batch->combiner->bump_matrix[st][order[k]]==
                  (st==2&&k==3&&full_draws>1?-9.5f:st?(float)(10*st+k)+.125f:0));
    }
    CHECK(fabsf(batch->vertices[0].color0[0]-0.12345f)<1e-6f);
    CHECK(batch->vertices[0].fog==1.0f);
}
static const Nv2aBackend full_backend={be_clear,full_draw,be_flip};

int main(void)
{
    if(upstream_backend_main()) return 1;
    nv2a_backend_register(&full_backend);
    m(0x0208,0x0008);m(0x0200,64<<16);m(0x0204,64<<16);
    m(0x020C,(256<<16)|256);m(0x0314,0);m(0x0328,0);m(0x02A4,0);
    m(0x1D98,2|(20<<16));m(0x1D9C,3|(30<<16));
    m(0x17CC,1);m(0x17F8,0x1234);m(0x02A8,0xAABBCCDD);
    const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    for(unsigned i=0;i<16;++i)mf(0x0680+4*i,identity[i]);
    for(unsigned i=0;i<4;++i)nv2a_vsh_constant_component(59,i,0);
    m(0x1E94,0);m(0x1720,0x2000);m(0x1760,2|(3<<4)|(12<<8));
    putf(0x2000,1);putf(0x2004,1);putf(0x2008,0);
    putf(0x200C,20);putf(0x2010,1);putf(0x2014,0);
    putf(0x2018,1);putf(0x201C,20);putf(0x2020,0);
    m(0x172C,0x3000);m(0x176C,2|(4<<4)|(16<<8));
    for(unsigned i=0;i<3;++i)for(unsigned c=0;c<4;++c)putf(0x3000+i*16+c*4,c==0?0.12345f:0.5f);
    for(unsigned st=0;st<4;++st) {
        m(0x1720+(9+st)*4,0x5000+st*0x100);m(0x1760+(9+st)*4,2|(4<<4)|(16<<8));
        for(unsigned i=0;i<3;++i)for(unsigned c=0;c<4;++c)
            putf(0x5000+st*0x100+i*16+c*4,c==3?2.0f+st:0.1f+st);
        unsigned base=0x1B00+st*0x40;
        m(base,0x7000+st*64);m(base+4,(2u<<24)|(2u<<20)|(1u<<16)|(0x0Bu<<8)|8|(st==3?4:0));
        m(base+8,4|(3<<8));m(base+0x14,0x02020000);m(base+0x20,0x6000);m(base+0x24,0x12345678);
        for(unsigned k=0;k<4;++k)mf(base+0x28+k*4,(float)(10*st+k)+.125f);
    }
    m(0x0AC0,0x08040000);m(0x0260,0x18140000);m(0x1E40,0xC00);m(0x0AA0,0xC00);
    m(0x0288,0xC);m(0x028C,0x1C80);m(0x1E60,1);m(0x1E70,0x8421);m(0x1E78,0x210000);
    m(0x17FC,5);m(0x1810,2u<<24);m(0x17FC,0);
    CHECK(full_draws==1);
    mf(0x1BB4,-9.5f);m(0x17FC,5);m(0x1810,2u<<24);m(0x17FC,0);
    CHECK(full_draws==2);
    /* The generic decoder must now honor the supplied palette too. */
    Nv2aTexture t={0};t.offset=0x7000;t.width=t.height=4;t.color=0x0B;t.palette=0x6000;
    for(unsigned i=0;i<16;++i){s_mem[0x7000+i]=(uint8_t)i;put32(0x6000+i*4,0xFF000000u+i);}
    uint32_t pixels[16];CHECK(nv2a_backend_decode_texture(&t,pixels));
    CHECK(pixels[0]==0xFF000000 && pixels[1]==0xFF000001 && pixels[4]==0xFF000002);
    nv2a_backend_register_execution_callbacks(submit_work,finish_work,hardware_count);
    nv2a_pb_set_semaphore_target(0x9000);put32(0x9000,0);m(0x1D70,42);
    CHECK(completions==1 && *(uint32_t *)(s_mem+0x9000)==42);
    m(0x17C8,0);m(0x17D0,0x9100);
    CHECK(resets==1 && *(uint32_t *)(s_mem+0x9108)==123 && *(uint32_t *)(s_mem+0x910C)==0);
    nv2a_pb_exec_submit();CHECK(submissions==1);nv2a_backend_register(NULL);m(0x17C8,0);CHECK(resets==1);
    put32(0x9000,0);nv2a_backend_register_execution_callbacks(submit_work,finish_work,hardware_count);
    nv2a_pb_set_subchannel_handler(image_method);nv2a_pb_exec_method(2,0x308,0x10001);
    CHECK(image_calls==1 && completions==2);nv2a_pb_set_subchannel_handler(NULL);
    /* Actual scalar raster fallback: all six valid earlier-input selections,
     * linear coordinates, unprojected q, and each matrix coefficient's effect. */
    nv2a_backend_register_execution_callbacks(NULL,NULL,NULL);
    m(0x0208,0x28);m(0x020C,256);m(0x0210,0x20000);m(0x17CC,0);
    m(0x1D98,63u<<16);m(0x1D9C,63u<<16);m(0x0314,0);m(0x0328,0);
    m(0x1E60,0);m(0x17F8,0);
    unsigned scalar_cases=0;
    for(unsigned target=1;target<4;++target)for(unsigned source=0;source<target;++source)
    for(unsigned component=0;component<4;++component){
        unsigned modes=0;
        for(unsigned st=0;st<4;++st){
            modes|=(st==target?6u:st<target?4u:0u)<<(st*5);
            for(unsigned vertex=0;vertex<3;++vertex)for(unsigned c=0;c<4;++c){
                float value=c==3?2.0f:st==target?.25f:st==source&&c==1?127.0f/255.0f:0;
                if(st==source&&c==2)value=127.0f/255.0f;
                putf(0x5000+st*0x100+vertex*16+c*4,value);
            }
        }
        unsigned base=0x1B00+target*0x40;
        m(base,0xB000);m(base+4,(1u<<16)|(0x12u<<8));m(base+8,3|(3<<8));
        m(base+0x10,8u<<16);m(base+0x14,0);m(base+0x1C,(2u<<16)|2);
        for(unsigned k=0;k<4;++k)mf(base+0x28+k*4,k==component?1.0f:0);
        put32(0xB000,0xFFFF0000);put32(0xB004,0xFF00FF00);
        put32(0xB008,0xFF0000FF);put32(0xB00C,0xFFFFFF00);
        m(0x1E70,modes);m(0x1E78,target<2?0:source<<(16+4*(target-2)));
        m(0x0288,8+target);m(0x028C,(0x18+target)<<8);
        m(0x17FC,5);m(0x1810,2u<<24);m(0x17FC,0);nv2a_pb_exec_finish();
        CHECK(*(uint32_t*)(s_mem+0x20000+(4*64+4)*4)==
              (component==0||component==3?0xFF00FF00:0xFF0000FF));
        ++scalar_cases;
    }
    printf("Bump register delivery and %u actual scalar raster cases checked\n",scalar_cases);
    if(!s_fail)puts("Full combiner, texture/palette, shader outputs and surface state forwarded");
    return s_fail;
}
