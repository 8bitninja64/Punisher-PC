/* Actual executor plus its existing synthetic fixtures. No title code. */
#include "oracle.c"
static int (*renderer_fixed)(const Nv2aSurface *,const Nv2aBatch *,const Nv2aFixedBatch *);
static unsigned fixed_calls,fixed_accepted;
static int reject_fixed;
static int corrupt_fixed;
static int counted_fixed(const Nv2aSurface *s,const Nv2aBatch *b,const Nv2aFixedBatch *r){
    ++fixed_calls;if(reject_fixed)return 0;
    Nv2aFixedBatch changed=*r;float constants[NV2A_FIXED_CONSTANTS][4];
    if(corrupt_fixed){memcpy(constants,r->constants,sizeof constants);constants[4][0]+=4;changed.constants=(const float (*)[4])constants;}
    int result=renderer_fixed(s,b,&changed);fixed_accepted+=result!=0;return result;
}
void fixed_submission_corrupt(int value){corrupt_fixed=value;}
int fixed_submission_init(void){return upstream_backend_main();}
void fixed_submission_bind(void){renderer_fixed=s_fixed_draw;}
void fixed_submission_select(int enabled,int reject){
    s_fixed_draw=enabled?counted_fixed:NULL;s_fixed_min_vertices=0;reject_fixed=reject;fixed_calls=fixed_accepted=0;
}
void fixed_submission_limit(unsigned minimum){s_fixed_min_vertices=minimum;}
unsigned fixed_submission_calls(int accepted){return accepted?fixed_accepted:fixed_calls;}
void fixed_submission_setup(unsigned mode,unsigned sample,unsigned unique,unsigned scenario){
    setup(mode,sample);
    m(0x0208,0x28);m(0x0200,64<<16);m(0x0204,64<<16);m(0x020C,(256<<16)|256);
    m(0x0210,0xa000);m(0x0214,0xe000);m(0x032c,0);
    s_gpu.color_mask=0x01010101;s_gpu.blend_enable=0;s_gpu.alpha_test=0;
    s_gpu.depth_test=s_gpu.depth_mask=s_gpu.zpass_enable=0;
    s_gpu.fog_enable=0;s_gpu.rc_seen=0;s_gpu.clip_plane_mode=0;
    memset(s_gpu.texs,0,sizeof s_gpu.texs);
    for(unsigned a=8;a<13;++a){m(0x1720+4*a,0);m(0x1760+4*a,0);}
    for(unsigned v=3;v<unique;++v)for(unsigned a=0;a<4;++a){
        unsigned address[4]={0x2000,0x7000,0x4000,0x6000};
        memcpy(s_mem+address[a]+v*16,s_mem+address[a]+(v%3)*16,16);
    }
    // Enlarge the fixture without changing its projection-depth contract.
    mf(0x0680,8);mf(0x0694,8);
    const float offset[4]={8,8,0,0};nv2a_vsh_set_constant(59,offset);
    if(scenario==1)s_gpu.fog_enable=1; // unsupported: CPU fallback
    if(scenario==2)mf(0x0680,NAN);     // unsupported nonfinite state
    if(scenario==3)putf(0x4000,NAN);   // unsupported nonfinite input
    if(scenario==4){mf(0x06b0,1);mf(0x06bc,-2);}// partial invalid: drop batch
    if(scenario==5)m(0x1760,0);      // absent position: drop batch
    if(scenario==6)mf(0x06bc,-1);    // wholly behind eye
    if(scenario==7){mf(0x06b0,1);mf(0x06bc,-3);}// eye crossing
    if(scenario==8){mf(0x06a0,1);mf(0x06a8,0);mf(0x06ac,-3);}// near crossing
    if(scenario==17)for(unsigned slot=0;slot<4;++slot)mf(0x048c+64*slot,0); // visible timing geometry
    if(scenario>=13&&scenario<=16){
        Texture *t=&s_gpu.texs[0];t->offset=0x9000;t->width=t->height=4;t->pitch=16;t->color=0x12;
        t->addr_u=t->addr_v=3;t->levels=1;t->filter=0x01010000;t->valid=1;
        for(unsigned i=0;i<16;++i)put32(0x9000+i*4,0xff201030u+i*0x00070305);
        unsigned attr=scenario==14?8:9;
        if(scenario!=15){m(0x1720+4*attr,0x8000);m(0x1760+4*attr,2|(2<<4)|(16<<8));
            for(unsigned v=0;v<3;++v){putf(0x8000+16*v,v==1?4:0);putf(0x8004+16*v,v==2?4:0);}}
        if(scenario==16){t->pitch=0;t->color=0x06; // normalized swizzled coordinates
            for(unsigned v=0;v<3;++v){putf(0x8000+16*v,v==1?1:0);putf(0x8004+16*v,v==2?1:0);}}
    }
}
void fixed_submission_clear(void){
    Nv2aSurface surface;Nv2aRenderState state;current_surface(&surface);current_render_state(&state);
    surface.clear_x=surface.clear_y=0;surface.clear_width=surface.clear_height=64;
    s_backend->clear(&surface,&state,0xf3,0xff102030,0xffffff00);
}
void fixed_submission_draw(unsigned count,unsigned unique,unsigned primitive,unsigned mutation){
    if(mutation)mf(0x0a10,.1f+.01f*(mutation&1));
    m(0x17fc,primitive);for(unsigned v=0;v<count;++v)m(0x1808,v%unique);m(0x17fc,0);
}
const void *fixed_submission_pixels(void){nv2a_pb_exec_finish();return s_mem+0xa000;}
void fixed_submission_drain(void){nv2a_pb_exec_submit();}
void *xbox_QueryContiguousAliases(void **physical,void **tiled,size_t *bytes){(void)physical;(void)tiled;(void)bytes;return NULL;}
void xbox_SetContiguousHostIo(void (*observer)(void *,size_t,int)){(void)observer;}
void xbox_SetContiguousHostAccess(void (*observer)(void *,size_t)){(void)observer;}
